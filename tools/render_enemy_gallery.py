#!/usr/bin/env python3
"""Render canonical non-retired enemy models and index runtime special actors.

Render the standard game archive, not optional HD: python3 tools/render_enemy_gallery.py
Special portraits use --preview-special to draw the runtime actor geometry.
"""
import argparse
import concurrent.futures
import hashlib
import html
import json
import math
import os
from pathlib import Path
import re
import subprocess
import tempfile
from zipfile import ZIP_DEFLATED, ZipFile
from PIL import Image, ImageDraw, ImageFont

ROOT=Path(__file__).resolve().parents[1]
OUT=ROOT/'review/enemy-gallery'

def caption(canvas,text):
    # The project uses bitmap fonts; normalize punctuation for PIL's bitmap face.
    text=text.replace('’',"'").replace('–','-').replace('—','-')
    strip=Image.new('RGB',(480,20),'#18171b')
    ImageDraw.Draw(strip).text((7,4),text,font=ImageFont.load_default_imagefont(),fill='#f4dfbd')
    canvas.paste(strip.resize((960,40),Image.Resampling.NEAREST),(0,720))

def sha(path):return hashlib.sha256(path.read_bytes()).hexdigest()

def roster():
    catalog=json.loads((ROOT/'review/catalog.json').read_text())
    retired=set(json.loads('['+(ROOT/'combat/retired-denizens.inc').read_text()+']'))
    candidates={k:v for k,v in catalog.items() if v['role'] in ('beast','denizen','apparition')}
    if not retired<=candidates.keys():raise ValueError('retired species missing from canonical catalog')
    header=(ROOT/'native/dungeon_light.hpp').read_text()
    table=re.search(r'dungeonSpecies\s*\{(.*?)\};',header,re.S)
    if not table:raise ValueError('cannot identify runtime species table')
    patrol=set(re.findall(r'"([a-z0-9_]+)"',table.group(1)))-retired
    if not patrol<=candidates.keys():raise ValueError('unknown runtime species')
    return {k:candidates[k] for k in sorted(candidates.keys()-retired)},sorted(patrol)

def capture(executable,slug,record,temp):
    target=temp/(slug+'.png')
    cmd=[str(executable),'--root',str(ROOT),'--preview-model',record['file'],'--preview',str(target)]
    subprocess.run(cmd,env={**os.environ,'SDL_VIDEODRIVER':'offscreen'},check=True,stdout=subprocess.DEVNULL)
    return target

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--executable',type=Path,default=ROOT/'build/dungeon_xr')
    parser.add_argument('--reuse',action='store_true',help='Reuse previously rendered canonical stills')
    parser.add_argument('--mimic',type=Path)
    parser.add_argument('--doppelganger',type=Path)
    args=parser.parse_args()
    actors,patrol=roster();OUT.mkdir(parents=True,exist_ok=True)
    records=[];font=ImageFont.load_default_imagefont()
    previous=json.loads((OUT/'manifest.json').read_text()) if (OUT/'manifest.json').exists() else {}
    prior={r['slug']:r for r in previous.get('records',[])}
    reusable=args.reuse and previous.get('archive_sha256')==sha(ROOT/'player/controls-models.bin') and previous.get('executable_sha256')==sha(args.executable)
    with tempfile.TemporaryDirectory(prefix='vesper-enemy-gallery-') as directory:
        temp=Path(directory)
        with concurrent.futures.ThreadPoolExecutor(max_workers=3) as pool:
            tasks={k:pool.submit(capture,args.executable,k,v,temp) for k,v in actors.items()
                   if not (reusable and (OUT/(k+'.jpg')).is_file() and prior.get(k,{}).get('asset_sha256')==sha(ROOT/v['file'])
                           and prior.get(k,{}).get('image_sha256')==sha(OUT/(k+'.jpg')))}
            for number,(slug,row) in enumerate(actors.items(),1):
                name=row['name'];image=OUT/(slug+'.jpg')
                if slug in tasks:
                    src=tasks[slug].result()
                    with Image.open(src) as im:
                        canvas=Image.new('RGB',(960,760),'#18171b');canvas.paste(im.convert('RGB').resize((960,720)),(0,0))
                    caption(canvas,f'{number:02d}  {name}  |  STANDARD MODEL')
                    canvas.save(image,quality=94,subsampling=0)
                elif prior[slug].get('number')!=number or prior[slug].get('name')!=name:
                    # Reuse pixels but never keep a retired-roster caption.
                    with Image.open(image) as im:canvas=im.convert('RGB').copy()
                    caption(canvas,f'{number:02d}  {name}  |  STANDARD MODEL')
                    canvas.save(image,quality=94,subsampling=0)
                records.append({'number':number,'slug':slug,'name':name,'image':image.name,'image_sha256':sha(image),
                                'asset':row['file'],'asset_sha256':sha(ROOT/row['file']),
                                'current_patrol':slug in patrol,'presentation':'native model preview, bind pose'})
    for slug,name,path in [('mimic','Mimic',args.mimic),('doppelganger','Doppelganger',args.doppelganger)]:
        if path is None:
            path=OUT/(slug+'.studio.png')
            subprocess.run([str(args.executable),'--root',str(ROOT),
                            '--preview-special',slug,'--preview',str(path)],
                           env={**os.environ,'SDL_VIDEODRIVER':'offscreen'},check=True,stdout=subprocess.DEVNULL)
        number=len(records)+1;image=OUT/(slug+'.jpg')
        with Image.open(path) as im:
            canvas=Image.new('RGB',(960,760),'#18171b');canvas.paste(im.convert('RGB').resize((960,720)),(0,0))
        caption(canvas,f'{number:02d}  {name}  |  NATIVE STUDIO')
        canvas.save(image,quality=94,subsampling=0)
        records.append({'number':number,'slug':slug,'name':name,'image':image.name,'image_sha256':sha(image),
                        'presentation':'native shared runtime geometry; default Candle Novice loadout' if slug=='doppelganger' else 'native shared runtime mimic geometry', 'screenshot_sha256':sha(path), 'geometry_source':'native/controls_scene.cpp'})
    sheets=[]
    for start in range(0,len(records),9):
        page=records[start:start+9];sheet=Image.new('RGB',(1440,1140),'#18171b')
        for i,row in enumerate(page):
            with Image.open(OUT/row['image']) as im:
                sheet.paste(im.resize((480,380),Image.Resampling.LANCZOS),((i%3)*480,(i//3)*380))
        name=f'contact-{start//9+1:02d}.jpg';sheet.save(OUT/name,quality=95,subsampling=0);sheets.append(name)
    columns=max(1,math.ceil(math.sqrt(len(records))))
    rows=max(1,(len(records)+columns-1)//columns)
    overview=Image.new('RGB',(240*columns,190*rows),'#18171b')
    for i,row in enumerate(records):
        x,y=(i%columns)*240,(i//columns)*190
        with Image.open(OUT/row['image']) as im:overview.paste(im.resize((240,190),Image.Resampling.LANCZOS),(x,y))
        # Large bitmap numerals remain readable at overview scale.
        label=Image.new('RGB',(28,10),'#18171b')
        ImageDraw.Draw(label).text((1,0),f'{row["number"]:02d}',font=font,fill='#f4dfbd')
        overview.paste(label.resize((56,20),Image.Resampling.NEAREST),(x+2,y+2))
    overview.save(OUT/'overview.jpg',quality=95,subsampling=0)
    manifest={'scope':f'{len(actors)} selected canonical non-retired denizens plus {len(records)-len(actors)} native special actors',
              'patrol_species_current':patrol,'retired_source':'combat/retired-denizens.inc',
              'archive':'player/controls-models.bin','archive_sha256':sha(ROOT/'player/controls-models.bin'),
              'executable_sha256':sha(args.executable),'records':records,'contact_sheets':sheets,'overview':'overview.jpg','special_sources':{p:sha(ROOT/p) for p in ('native/controls_scene.cpp','native/controls_scene.hpp','native/mimic_art.hpp','native/controls_xr.cpp','native/controls_gl.hpp')}}
    (OUT/'manifest.json').write_text(json.dumps(manifest,indent=2)+'\n')
    images=''.join(f'<a href="{html.escape(r["image"])}"><img loading="lazy" src="{html.escape(r["image"])}"><span>{r["number"]:02d} {html.escape(r["name"])}</span></a>' for r in records)
    sheets_html='<a href="overview.jpg">All actors overview</a> &nbsp; '+ ' '.join(f'<a href="{p}">{p}</a>' for p in sheets)
    (OUT/'index.html').write_text('<!doctype html><meta charset="utf-8"><meta name="viewport" content="width=device-width"><title>Standard enemy gallery</title><style>body{background:#17151b;color:#eee2d0;font:16px sans-serif;margin:2rem}a{color:#dfc09b}.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(280px,1fr));gap:1rem}img{width:100%;display:block}.grid a{background:#211e24;padding:.5rem;text-decoration:none}</style><h1>Standard enemy gallery</h1><p>Canonical non-retired models and native special encounters. Individual previews are bind poses; current patrol eligibility is listed in the manifest.</p><p>'+sheets_html+'</p><div class="grid">'+images+'</div>')
    if len(records)==len(actors)+2:
        archive=OUT.with_suffix('.zip');tmp=archive.with_suffix('.tmp')
        with ZipFile(tmp,'w',ZIP_DEFLATED,compresslevel=4) as z:
            for p in [OUT/'index.html',OUT/'manifest.json',OUT/'overview.jpg',*(OUT/x for x in sheets),*(OUT/r['image'] for r in records)]:z.write(p,p.relative_to(OUT.parent))
        tmp.replace(archive)
    # Delete only artifacts indexed by the previous gallery, never source art.
    keep={r['image'] for r in records}|set(sheets)
    for stale in [*(r.get('image','') for r in previous.get('records',[])),*previous.get('contact_sheets',[])]:
        path=OUT/stale
        if stale and stale not in keep and path.parent==OUT and path.is_file():path.unlink()
    print(f'Rendered {len(actors)} standard actors, {len(records)-len(actors)} runtime specials; patrol selection {patrol}')

if __name__=='__main__':main()
