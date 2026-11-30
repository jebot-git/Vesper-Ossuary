"""Extract the active subjects from the source art department's multi-figure plates."""
import json
from pathlib import Path

from PIL import Image


def save_panel(source, destination, row, column, split, dividers):
    with Image.open(source) as plate:
        w, h = plate.size
        left, right = dividers[column:column+2]
        top, bottom = (0, split) if row == 0 else (split, 1)
        box = (round(w*left), round(h*top), round(w*right), round(h*bottom))
        plate.crop(box).convert('RGB').save(destination, quality=94, subsampling=0)


def boundaries(count):
    return [i/count for i in range(count+1)]


def crop_enemies(root, out, actors):
    source = root/'reference/three-roster'
    layouts = json.loads((source/'plate-rows.json').read_text())
    wards = json.loads((source/'ward-plates.json').read_text())['plates']
    layouts.update({name: [entry['top'], entry['bottom']] for name,entry in wards.items()})
    # These three-quarter portraits have irregular gutters. Use the painted
    # dividers in the original hero sheets rather than bisecting wide poses.
    heroes = {
        'bestiary.png': (.402, [[0,.266,.526,.788,1], [0,.306,.585,1]]),
        'reliquaries.png': (.502, [[0,.488,1], [0,.294,.631,1]]),
    }
    directory = out/'concepts'
    directory.mkdir(exist_ok=True)
    for actor in actors:
        plate = Path(actor['concept']).name
        row = actor.pop('conceptRow')-1
        col = actor.pop('conceptColumn')-1
        ids = layouts[plate][row]
        if ids[col] != actor['id']:
            raise ValueError(f'Concept index mismatch for {actor["id"]}')
        split = .455 if plate in wards else .5
        dividers = boundaries(len(ids))
        if plate in heroes:
            split, by_row = heroes[plate]
            dividers = by_row[row]
        filename = actor['id']+'.jpg'
        save_panel(source/plate, directory/filename, row, col, split, dividers)
        actor['concept'] = 'review/three-roster/concepts/'+filename


def crop_equipment(root, out, assets, subjects):
    directory = out/'concepts'
    directory.mkdir(exist_ok=True)
    written = set()
    for asset in assets:
        if not asset.get('concept'):
            continue
        source = root/asset['concept']
        plate = source.stem
        subject = asset.get('setId',asset['id'])
        ids = subjects[plate]
        per_row = len(ids)//2
        row,col = divmod(ids.index(subject),per_row)
        filename = subject+'.jpg'
        if subject not in written:
            dividers = boundaries(per_row)
            if plate == 'relics':
                dividers = [[0,.24,.715,1], [0,.32,.73,1]][row]
            save_panel(source,directory/filename,row,col,.51 if plate=='relics' else .5,dividers)
            written.add(subject)
        asset['concept'] = 'review/three-equipment/concepts/'+filename
