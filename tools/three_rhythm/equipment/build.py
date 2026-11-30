"""Build and audit the independent Three.js equipment library."""
import argparse
from collections import Counter
import json
import os
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
import zipfile

import numpy as np

from records import ROOT, records
import audit
from build_attacks import Skin
from check_armour import check_skin

HERE = Path(__file__).resolve().parent
sys.path.insert(0,str(HERE.parent))
from concept_crops import crop_equipment
CONCEPTS = {
    'relics': ('vesper_tollfork','hourhand_rapier','last_processional','condemned_visage','choir_diadem','circuit_censer'),
    'wardrobe': ('candle_novice','blind_suturer','rook_courier','bell_verger',
                 'organ_sentinel','gate_custodian','moon_paladin','reliquary_escort'),
    'supplies': ('mercy_phial','pilgrim_lantern','suture_spool','lancet_key','trail_sack',
                 'armour_patchwork','aether_cartridges','wake_register'),
}


def check(out, rows, *, record=False):
    manifest = out/'manifest.json'
    pack = json.loads(manifest.read_text())
    by_id = {r['id']:r for r in rows}
    assets = pack['assets']
    if len(assets)!=len(rows) or {a['id'] for a in assets}!=set(by_id):
        raise ValueError('Missing or duplicated equipment ID')
    actual = {f.relative_to(out).as_posix() for f in (out/'models').glob('*.glb')}
    expected = {f'models/{id}.glb' for id in by_id}
    if actual != expected or {r['file'] for r in assets} != expected:
        raise ValueError(f'Equipment GLB set mismatch: missing {expected-actual}, stale {actual-expected}')
    geometry=set()
    audit.ROOT=out
    for a in assets:
        id=a['id']
        r=by_id[id]
        path=out/a['file']
        result=audit.audit(path,dict(role=r['category'],triangle_cap=r['cap']))
        if (result['triangles']!=a['triangles'] or result['clips']!=a['clips']
                or result['geometry_sha256'] in geometry):
            raise ValueError(f'{id}: geometry or clip manifest mismatch')
        geometry.add(result['geometry_sha256'])
        if record:
            a['sha256']=result['sha256']
            for plate,subjects in CONCEPTS.items():
                if r.get('setId',id) in subjects:
                    a['concept']='reference/three-equipment/'+plate+'.png'
        elif a['sha256']!=result['sha256']:
            raise ValueError(f'{id}: file fingerprint mismatch')
        skin=Skin(path)
        if not a['clips'] or not np.isfinite(skin.inverse).all():
            raise ValueError(f'{id}: invalid skin or empty motion set')
        if a['category']=='armour':
            avatar=r['rig']['joints']
            check_skin(path,r['slot'],r['piece'],avatar)
        if a['category']=='item':
            for clip in skin.clips.values():
                if not clip['channels']:
                    raise ValueError(f'{id}: empty action')
                animated=False
                for ch in clip['channels']:
                    track=clip['samplers'][ch['sampler']]
                    values=skin.array(track['output'])
                    times=skin.array(track['input']).ravel()
                    if not np.isfinite(values).all() or np.any(np.diff(times)<=0):
                        raise ValueError(f'{id}: invalid keys')
                    if not np.allclose(values[0],values[-1]):
                        raise ValueError(f'{id}: action failed to recover')
                    animated |= bool(np.max(np.abs(values-values[0]))>1e-5)
                if not animated:
                    raise ValueError(f'{id}: static action')
    if record:
        crop_equipment(ROOT,out,assets,CONCEPTS)
        manifest.write_text(json.dumps(pack,indent=2)+'\n')
    referenced = {Path(a['concept']).name for a in assets if a.get('concept')}
    actual_crops = {file.name for file in (out/'concepts').glob('*.jpg')}
    if referenced != actual_crops:
        raise ValueError(f'Equipment concept set mismatch: missing {referenced-actual_crops}, stale {actual_crops-referenced}')
    counts=Counter(a['category'] for a in assets)
    print(dict(counts),sum(len(a['clips']) for a in assets),'clips;',len(geometry),'distinct skins')


def gallery_files(assets):
    counts=Counter(a['category'] for a in assets if a['category']!='armour')
    counts['armour']=len({a['setId'] for a in assets if a['category']=='armour'})
    return ['equipment.webp','item-icons.png','sleeve-fit.jpg',
            *(f'{category}-{page+1:02d}.jpg' for category,count in counts.items()
              for page in range((count+15)//16))]


def invalidate_gallery(out, previous, current):
    if [(a['id'],a.get('sha256')) for a in previous]==[(a['id'],a['sha256']) for a in current]:
        return
    for name in set(gallery_files(previous)+gallery_files(current)):
        (out/name).unlink(missing_ok=True)


def bundle(out,dest):
    dest.parent.mkdir(parents=True,exist_ok=True)
    with TemporaryDirectory(dir=dest.parent) as tmp:
        path=Path(tmp)/'equipment.zip'
        with zipfile.ZipFile(path,'w',compression=zipfile.ZIP_DEFLATED,compresslevel=6) as z:
            assets=json.loads((out/'manifest.json').read_text())['assets']
            concepts={Path(a['concept']).name for a in assets if a.get('concept')}
            paths=['manifest.json','textures/ward_detail.png','textures/ward_orm.png',
                   *(a['file'] for a in assets),*(f'concepts/{name}' for name in sorted(concepts))]
            paths.extend(name for name in gallery_files(assets) if (out/name).is_file())
            if (out/'native/bindings.json').is_file():
                archives=json.loads((out/'native/bindings.json').read_text())['archives']
                paths.extend(['native/bindings.json',*(f'native/{name}' for name in archives)])
            for name in paths:
                z.write(out/name,Path('review/three-equipment')/name)
            files=[*HERE.glob('*.mjs'),HERE/'index.html',HERE/'README.md',HERE.parent/'gltf.mjs',
                   HERE.parent/'remodel/kit.mjs',HERE.parent/'remodel/surfaces.mjs',
                   HERE.parent/'package.json',HERE.parent/'package-lock.json',ROOT/'player/arms.glb',
                   ROOT/'textures/player_skin.png',ROOT/'textures/player_skin_orm.png']
            for file in files:z.write(file,file.relative_to(ROOT))
            z.writestr('README.txt','Vesper Ossuary · Three.js equipment\n\n'
                       'Models live under review/three-equipment/models. Keep the sibling textures directory.\n'
                       'From this extracted folder, run npm ci --prefix tools/three_rhythm and then\n'
                       'python3 -m http.server 8174 --bind 127.0.0.1\n'
                       'Open http://127.0.0.1:8174/tools/three_rhythm/equipment/ to inspect the models.\n')
        os.replace(path,dest)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output',type=Path,default=ROOT/'review/three-equipment')
    parser.add_argument('--validate-only',action='store_true')
    parser.add_argument('--zip',type=Path,help='package the equipment exports, viewer and concept plates')
    args=parser.parse_args()
    out=args.output.resolve()
    rows=records()
    if args.validate_only:
        check(out,rows)
    else:
        out.mkdir(exist_ok=True,parents=True)
        with TemporaryDirectory(dir=out.parent) as tmp:
            source=Path(tmp)/'briefs.json'
            source.write_text(json.dumps(rows))
            stage=Path(tmp)/'export'
            subprocess.run(['node',HERE/'build.mjs',source,stage],check=True)
            check(stage,rows,record=True)
            for subdir in ('models','textures','concepts'):
                (out/subdir).mkdir(exist_ok=True)
                for file in (stage/subdir).iterdir():
                    os.replace(file,out/subdir/file.name)
            current = json.loads((stage/'manifest.json').read_text())['assets']
            previous=json.loads((out/'manifest.json').read_text())['assets'] if (out/'manifest.json').is_file() else []
            invalidate_gallery(out,previous,current)
            crops = {Path(a['concept']).name for a in current if a.get('concept')}
            for stale in (out/'concepts').glob('*.jpg'):
                if stale.name not in crops:
                    stale.unlink()
            keep = {row['id'] for row in rows}
            for retired in (out/'models').glob('*.glb'):
                if retired.stem not in keep:
                    retired.unlink()
            os.replace(stage/'manifest.json',out/'manifest.json')
    if args.zip:
        if (out/'native').is_dir():
            subprocess.run([sys.executable,HERE/'native_handoff.py','--pack',out,'--verify-only'],check=True)
        bundle(out,args.zip.resolve())
