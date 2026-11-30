"""Generate the independent Three.js roster and verify the exported geometry and clips."""
import argparse
from hashlib import sha256
import os
import json
from pathlib import Path
import struct
import subprocess
import sys
import zipfile
from tempfile import TemporaryDirectory

import numpy as np

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path.insert(0, str(ROOT / 'tools'))
import audit
from build_attacks import Skin


def load(path):
    return json.loads(path.read_text())


def active_residents():
    # Native activeDenizen() reads this same C++ string initializer.
    source = (ROOT/'combat/retired-denizens.inc').read_text().strip().rstrip(',')
    retired = set(json.loads('[' + source + ']'))
    residents = set(load(ROOT/'combat/attacks.json')['actors'])
    if not retired <= residents:
        raise ValueError(f'Unknown entries in native retirement list: {sorted(retired - residents)}')
    return residents - retired


SPECIALS = {'mimic','doppelganger'}


def records():
    catalog = load(ROOT/'review/catalog.json')
    attacks = load(ROOT/'combat/attacks.json')['actors']
    donors = load(ROOT/'art-upgrades/denizens/manifest.json')['models']
    # Match the nearest projection colors in linear RGB for each finish. Average
    # among nearby tones so a tiny highlight cannot tint the whole costume.
    pigments = {'bone': (204,188,148), 'brass': (174,129,63), 'iron': (81,89,95),
                'cloth': (116,44,54), 'skin': (171,110,101), 'glass': (71,141,147),
                'ember': (251,164,78), 'hide': (109,76,65), 'wax': (209,166,124),
                'teal': (56,105,105)}
    for id in sorted(active_residents()):
        design = attacks[id]
        row = catalog[id]
        path = ROOT/row['file']
        with path.open('rb') as stream:
            size, = struct.unpack_from('<I', stream.read(20),12)
            doc = json.loads(stream.read(size))
        index = doc['meshes'][0]['primitives'][0]['attributes']['POSITION']
        projection = ROOT/donors[id]['rgb']
        if sha256(projection.read_bytes()).hexdigest()!=donors[id]['rgb_sha256']:
            raise ValueError('HD projection fingerprint differs for '+id)
        sample = np.load(projection).reshape(-1,3)/255
        tints = {}
        for key, rgb in pigments.items():
            linear = ((np.array(rgb)/255+.055)/1.055)**2.4
            distance = ((sample-linear)**2).sum(axis=1)
            nearest = sample[distance<=np.quantile(distance,.07)].mean(axis=0)
            tints[key] = np.round(.75+.25*np.clip(nearest/linear,.18,1),4).tolist()
        yield dict(id=id, name=row['name'], role=row['role'], cap=row['triangle_cap'],
                   height=row['rest_height_m'], floor=doc['accessors'][index]['min'][1], clips=row['clips'],
                   socketNames={k:v['joint'] for k,v in design['sockets'].items()},
                   action=design['attack']['clip'].removeprefix('attack_'),
                   donor=donors[id]['donor_sha256'], tints=tints)
    for id, height, weapon, weak, action in [('mimic',.80,'Hinge','Keyhole','crush'),
                                             ('doppelganger',1.78,'Hand','Mirror','sweep')]:
        yield dict(id=id,name=id.title(),role='special',cap=5000,height=height,floor=0,
                   clips=sorted(['idle','advance','attack_'+action,'dodge','counter','stagger','omen',
                                 'rupture_idle','rupture_advance','rupture_attack','rupture_counter']),
                   socketNames=dict(weapon=weapon,weakpoint=weak),action=action,tints={})


def finish_manifest(out):
    sys.path.insert(0, str(HERE.parent))
    from concept_crops import crop_enemies
    manifest = load(out/'manifest.json')
    reference = ROOT/'reference/three-roster'
    plates = load(reference/'plate-rows.json')
    ward = load(reference/'ward-plates.json')
    for file, entry in ward['plates'].items():
        plates[file] = [entry['top'],entry['bottom']]
    concepts = {}
    for file,rows in plates.items():
        if not (reference/file).is_file():
            raise FileNotFoundError(reference/file)
        for row,ids in enumerate(rows,1):
            for column,id in enumerate(ids,1):
                concepts[id] = dict(concept='reference/three-roster/'+file,conceptRow=row,conceptColumn=column)
    for actor in manifest['actors']:
        actor.update(concepts[actor['id']])
        skin = Skin(out/actor['file'])
        is_front = 'attack_volley' in actor['clips'] or 'attack_tackle' in actor['clips']
        sockets = {}
        for key,name in actor.pop('socketNames').items():
            mode = 'weak' if key=='weakpoint' else 'distal' if key=='weapon' and not is_front else 'front'
            sockets[key] = skin.socket(actor['id'],name,mode)
        actor['sockets'] = sockets
        actor['sha256'] = sha256((out/actor['file']).read_bytes()).hexdigest()
    crop_enemies(ROOT, out, manifest['actors'])
    (out/'manifest.json').write_text(json.dumps(manifest,indent=2)+'\n')


def validate(out, native):
    doc = load(out/'manifest.json')
    expected = active_residents() | SPECIALS
    if len(doc['actors'])!=len(expected) or {a['id'] for a in doc['actors']}!=expected:
        raise ValueError('Expected the active native resident roster and both encounter specials')
    files = {a['file'] for a in doc['actors']}
    actual = {p.relative_to(out).as_posix() for p in (out/'models').glob('*.glb')}
    if files != actual:
        raise ValueError(f'Unexpected or missing roster GLBs: {sorted(files ^ actual)}')
    expected_concepts = {Path('concepts')/(a['id']+'.jpg') for a in doc['actors']}
    if expected_concepts != {p.relative_to(out) for p in (out/'concepts').glob('*.jpg')}:
        raise ValueError('Model roster and cropped reference directory differ')
    if any(a['concept'] != f"review/three-roster/concepts/{a['id']}.jpg" for a in doc['actors']):
        raise ValueError('Invalid active concept reference')
    geometries = set()
    attacks = {}
    catalog = {}
    audit.ROOT = out
    for actor in doc['actors']:
        id = actor['id']
        checked = audit.audit(out/actor['file'],actor)
        if (checked['geometry_sha256'] in geometries or checked['clips']!=actor['clips']
                or checked['sha256']!=actor['sha256'] or checked['triangles']!=actor['triangles']):
            raise ValueError('Duplicate geometry or manifest mismatch for '+id)
        skin = Skin(out/actor['file'])
        attack = next(n for n in actor['clips'] if n.startswith('attack_'))
        for kind,socket in actor['sockets'].items():
            mode = 'weak' if kind=='weakpoint' else 'distal' if kind=='weapon' and attack not in ('attack_tackle','attack_volley') else 'front'
            if skin.socket(id,socket['joint'],mode)!=socket:
                raise ValueError(id+' surface socket mismatch on '+kind)
        geometries.add(checked['geometry_sha256'])
        catalog[id] = {**actor,'role':'denizen' if actor['role']=='special' else actor['role']}
        names=actor['clips']
        attacks[id] = dict(sockets=actor['sockets'], attack=dict(clip=next(n for n in names if n.startswith('attack_'))),
                           movement=dict(clip='fold' if 'fold' in names else 'dodge'),
                           stagger=dict(clip='stagger'),counter=dict(clip='counter'))
    if native:
        with TemporaryDirectory() as temp:
            root=Path(temp)
            for name in ('review','combat'):
                (root/name).mkdir()
            for name in ('models','textures'):
                (root/name).symlink_to(out/name)
            (root/'review/catalog.json').write_text(json.dumps(catalog))
            (root/'combat/attacks.json').write_text(json.dumps(dict(actors=attacks)))
            (root/'combat/player-weapons.json').write_text('{}')
            subprocess.run([native,root],check=True)
    print(f'{len(geometries)} distinct skins, {sum(len(a["clips"]) for a in doc["actors"])} clips verified')


def invalidate_gallery(out, actors):
    path = out/'manifest.json'
    if path.is_file():
        previous = load(path)['actors']
        if [(a['id'],a['sha256']) for a in previous] == [(a['id'],a['sha256']) for a in actors]:
            return
    # All of these renders depend on the roster. Even a single replacement
    # invalidates the otherwise correctly numbered sheets and animation.
    for path in [*out.glob('roster-[0-9][0-9].jpg'),out/'lineup.jpg',out/'design-comparison.jpg',out/'attacks.webp']:
        path.unlink(missing_ok=True)


def bundle(out, destination):
    # Retain the repository-relative paths used by the GLBs and concept index.
    destination.parent.mkdir(parents=True,exist_ok=True)
    with TemporaryDirectory(dir=destination.parent) as temp:
        archive=Path(temp)/'roster.zip'
        with zipfile.ZipFile(archive,'w',compression=zipfile.ZIP_DEFLATED,compresslevel=6) as writer:
            actors = load(out/'manifest.json')['actors']
            files = ['manifest.json','textures/ward_detail.png','textures/ward_orm.png',
                     *(a['file'] for a in actors), *(f"concepts/{a['id']}.jpg" for a in actors)]
            # Match the sheet renderer's 16-model pages. A leftover large-roster
            # sheet or arbitrary image in a review directory cannot enter the pack.
            gallery = ['lineup.jpg','attacks.webp','design-comparison.jpg',
                       *(f'roster-{i+1:02d}.jpg' for i in range((len(actors)+15)//16))]
            for name in sorted(files+[n for n in gallery if (out/n).is_file()]):
                writer.write(out/name,Path('review/three-roster')/name)
            for path in [HERE/'viewer.mjs',HERE/'motion.mjs',HERE/'index.html',HERE/'README.md',
                         HERE.parent/'package.json',HERE.parent/'package-lock.json']:
                writer.write(path,path.relative_to(ROOT))
            writer.writestr('README.txt',
                f'Vesper Ossuary: {len(actors)} active Three.js enemy remodels\n\n'
                'The GLBs are in review/three-roster/models. Keep the sibling textures directory.\n'
                'The active character references are in review/three-roster/concepts.\n\n'
                'To use the included viewer, run these commands from the extracted folder:\n'
                '  npm ci --prefix tools/three_rhythm\n  python3 -m http.server 8174 --bind 127.0.0.1\n'
                'Then open http://127.0.0.1:8174/tools/three_rhythm/remodel/ in your browser.\n'
                'The full rebuild and native validation scripts live in the Vesper Ossuary repository.\n')
        os.replace(archive,destination)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output',type=Path,default=ROOT/'review/three-roster')
    parser.add_argument('--validate-only',action='store_true')
    parser.add_argument('--zip',type=Path,help='package models, textures, concepts and gallery for download')
    parser.add_argument('--native',type=Path,help='also exercise the C++ WorldMesh and animation handoff')
    args=parser.parse_args()
    out=args.output.resolve()
    if not args.validate_only:
        curves=dict(sway=load(ROOT/'motion/kimodo-sway.json')['lateral'],brace=load(ROOT/'motion/brace.json')['depth'])
        out.mkdir(parents=True,exist_ok=True)
        with TemporaryDirectory(dir=out.parent) as temp:
            source=Path(temp)/'briefs.json'
            staged=Path(temp)/'export'
            source.write_text(json.dumps(dict(records=list(records()),curves=curves)))
            subprocess.run(['node',HERE/'build.mjs',source,staged],check=True)
            finish_manifest(staged)
            validate(staged,args.native.resolve() if args.native else None)
            actors = load(staged/'manifest.json')['actors']
            invalidate_gallery(out, actors)
            expected_files = {a['file'] for a in actors}
            old_models = [p for p in (out/'models').glob('*.glb') if p.relative_to(out).as_posix() not in expected_files]
            active_crops = {actor['id']+'.jpg' for actor in actors}
            old_concepts = [p for p in (out/'concepts').glob('*.jpg') if p.name not in active_crops]
            for subdir in ('models','textures','concepts'):
                (out/subdir).mkdir(exist_ok=True)
                for file in (staged/subdir).iterdir():
                    os.replace(file,out/subdir/file.name)
            for path in old_models+old_concepts:
                path.unlink()
            os.replace(staged/'manifest.json',out/'manifest.json')
    else:
        validate(out,args.native.resolve() if args.native else None)
    if args.zip:
        bundle(out,args.zip.resolve())
