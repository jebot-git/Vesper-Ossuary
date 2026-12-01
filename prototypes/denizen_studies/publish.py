"""Publish the offline field atlas from Blender's rendered RGBA plates."""
from argparse import ArgumentParser
import hashlib
from collections import Counter
from html import escape
from pathlib import Path
import json
import math
import re
from PIL import Image, ImageDraw, ImageFont

BASE = Path(__file__).resolve().parent
CELL = 384
PAPER = '#eae5d8'
INK = '#262824'
TEXT = '#53574b'
RULE = '#bdbba9'
MAP = ('Front', 'Right', 'Back', 'Left')


def font(directory, face, size):
    filename = {'title':'LiberationSerif-Regular.ttf','body':'LiberationSans-Regular.ttf',
                'code':'LiberationMono-Regular.ttf'}[face]
    if directory:
        return ImageFont.truetype(str(directory / filename), size)
    try:
        return ImageFont.truetype(filename,size)
    except OSError:
        return ImageFont.load_default(size=size)


def blanks(shape):
    return Image.new('RGB', shape, PAPER)


def trim_cell(img, column, row):
    x,y = column*CELL,row*CELL
    result = img.crop((x,y,x+CELL,y+CELL))
    alpha = result.getchannel('A')
    box = alpha.getbbox()
    if not box or alpha.getextrema()[1] < 235:
        raise ValueError(f'Empty view at row {row}, column {column}')
    if min(box[0],box[1],CELL-box[2],CELL-box[3]) < 3:
        raise ValueError(f'Clipped view at row {row}, column {column}: {box}')
    return result


def designation(data, index):
    if index<32:
        floor=index//4
        return f'Floor {floor+1} · {data["floors"][floor]}', ('Landmark' if index%4==3 else 'Resident')
    if index<34:
        return 'All floors', ('Roaming scout' if index==32 else 'Roaming caller')
    if index==34:
        return 'Mirror encounter','Doppelganger'
    floor=index-35
    return f'Floor {floor+1} · {data["floors"][floor]}','Mimic disguise'


def plate(path, data, index, images, measure, fonts):
    title,body,code=fonts
    img=blanks((CELL*4, CELL+140))
    draw=ImageDraw.Draw(img)
    district,role=designation(data,index)
    draw.text((25,14),data['title'].upper(),font=code,fill=TEXT)
    draw.text((25,35),data['forms'][index]['name'],font=title,fill=INK)
    draw.text((CELL*4-24,24),district,font=body,fill=INK,anchor='ra')
    draw.text((CELL*4-24,51),role,font=code,fill=TEXT,anchor='ra')
    draw.line((24,87,CELL*4-24,87),fill=RULE)
    for col,part in enumerate(images):
        img.paste(part,(col*CELL,91),part)
        draw.text((col*CELL+CELL//2, CELL+95),MAP[col].upper(),font=code,fill=TEXT,anchor='ma')
    # A metric scale in shared projection rather than an arbitrary painted legend.
    metres=.25 if measure['pixels_per_metre'] < 320 else .10
    width=round(metres*measure['pixels_per_metre'])
    y=img.height-14
    draw.line((24,y,24+width,y),fill=INK,width=2)
    for x in (24,24+width):
        draw.line((x,y-3,x,y+1),fill=INK,width=2)
    draw.text((31+width,y-8),f'{metres*100:.0f} cm',font=code,fill=TEXT,anchor='lm')
    img.save(path,quality=88,method=4)


def image_tag(path, alt, lazy=True):
    return f'<img src="{escape(path,quote=True)}" alt="{escape(alt,quote=True)}"'+(' loading="lazy"' if lazy else '')+'>'


def html_page(title,body):
    return f'''<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>{escape(title)} · Vesper Ossuary</title><link rel="stylesheet" href="atlas.css"></head>
<body>{body}</body></html>'''


def check_data(data):
    assert len(data['floors'])==8 and len(set(data['floors']))==8
    assert isinstance(data['mimic'],str) and data['mimic'].strip()
    assert len(data['palette'])==4 and all(re.fullmatch(r'#?[a-fA-F0-9]{6}',c) for c in data['palette'])
    forms=data['forms']
    assert len(forms)==43 and len({f['name'] for f in forms})==43
    ms=data['motion_study']
    assert 0<=ms['form']<32 and ms['form']%4==3
    assert all(len(ms[phase])==3 for phase in ('gait','attack'))
    for f in forms:
        assert all(isinstance(f[k],str) and f[k].strip() for k in ('name','shape','move','attack'))
    geometries=set()
    for f in forms+ms['gait']+ms['attack']:
        anatomy=Counter(part[0] for part in f['parts'])
        for kind,n in (('skull',1),('thorax',1),('basin',1),('palm',2),('foot',2)):
            assert anatomy[kind]>=n, f"Missing {kind} in {f.get('name',f.get('label'))}"
        signature=hashlib.sha256(json.dumps(f['parts']).encode()).digest()
        if f in forms:
            assert signature not in geometries, 'Duplicate maquette'
            geometries.add(signature)
        for kind,x,y,z,rx,ry,rz,m,t,*pitch in f['parts']:
            assert len(pitch)<=1 and all(math.isfinite(a) for a in pitch)
            assert kind in ('egg','ring','box','cone','thorax','basin','jaw','skull','foot','palm','muscle','shank','finger') and m in (0,1,2,3)
            assert min(rx,ry,rz)>0 and all(math.isfinite(n) for n in (x,y,z,rx,ry,rz,t))
    for phase in ('gait','attack'):
        assert len({json.dumps(p['parts']) for p in ms[phase]})==3


def model_links(slug, key):
    stem=f'models/denizens/{slug[:2]}/{key}'
    return f'<a href="{stem}.glb">GLB</a> · <a href="{stem}.md3">MD3</a>'


def publish(source, raw, fonts):
    data=json.loads(source.read_text())
    check_data(data)
    slug=source.stem
    folder=BASE/'plates'/slug
    folder.mkdir(parents=True,exist_ok=True)
    prefix='plates/'+slug+'/'
    meta=json.loads((raw/f'{slug}-scale.json').read_text())
    assert len(meta)==43
    heroes={}
    for i,form in enumerate(data['forms']):
        if i%6==0:
            with Image.open(raw/f'{slug}-{i:02}.png') as rendered:
                batch=rendered.convert('RGBA')
        row=i%6
        study=data['motion_study']['form']
        if i in (0,study,21,34):
            heroes[i]=trim_cell(batch,0,row)
        views=[trim_cell(batch,c,row) for c in range(1,5)]
        plate(folder/f'{i+1:02}.webp',data,i,views,meta[i],fonts)
    hero=blanks((CELL*3,CELL))
    for i,idx in enumerate((0,study,21)):
        hero.paste(heroes[idx],(CELL*i,0),heroes[idx])
    hero.save(folder/'collection.webp',quality=90,method=4)
    ms=data['motion_study']
    landmark=data['forms'][ms['form']]['name']
    painting='paintings/'+slug[:2]+'.webp'
    panels=['<section id="motion"><h2>Landmark study</h2><h3>'+escape(landmark)+'</h3>',
            '<figure class="painting">'+image_tag(painting,landmark+' anatomical concept painting')+
            '<figcaption>Painted development of the '+escape(landmark)+' maquette.</figcaption></figure>']
    with Image.open(raw/f'{slug}-motion.png') as im:
        for i,key in enumerate(('gait','attack')):
            strip=blanks((CELL*3,CELL))
            captions=[]
            for j,pose in enumerate(ms[key]):
                pic=trim_cell(im,j,i)
                strip.paste(pic,(j*CELL,0),pic)
                captions.append('<span>'+escape(pose['label'])+' · '+model_links(slug,f'{key}_{j+1}')+'</span>')
            strip.save(folder/f'{key}.webp',quality=88)
            panels.append(f'<figure><h4>{key.title()}</h4>'+image_tag(prefix+key+'.webp',key+' of '+data['forms'][ms['form']]['name'])+
                          '<figcaption class="poses">'+''.join(captions)+'</figcaption></figure>')
    panels.append('</section>')
    def article(i):
        form=data['forms'][i]
        district,role=designation(data,i)
        reference=form.get('reference','')
        if not isinstance(reference,str):
            reference=''
        info=[('Anatomy',form['shape']),('Movement',form['move']),('Attack',form['attack'])]
        return (f'<article id="form-{i+1}"><header><p>{escape(role)}</p><h3>{escape(form["name"])}</h3></header>'
                +'<a href="'+prefix+f'{i+1:02}.webp">'+image_tag(prefix+f'{i+1:02}.webp',form['name']+' in front, right, back and left views')+'</a>'
                +'<p>'+model_links(slug,f'{i+1:02}')+'</p><dl>'+''.join('<div><dt>'+k+'</dt><dd>'+escape(v)+'</dd></div>' for k,v in info)+'</dl>'
                +('<p class="studyref">Design reference · '+escape(reference)+'</p>' if reference else '')+'</article>')
    floors=[]
    for f,floor in enumerate(data['floors']):
        group=[*range(f*4,f*4+4),35+f]
        floors.append(f'<section id="floor-{f+1}"><h2>Floor {f+1} <em>{escape(floor)}</em></h2>'+''.join(article(i) for i in group)+'</section>')
    special='<section id="shared"><h2>Across all floors</h2>'+''.join(article(i) for i in range(32,35))+'</section>'
    nav='<nav aria-label="Floor index"><a href="index.html">All sets</a><a href="#motion">Motion</a>'+''.join(f'<a href="#floor-{i}">F{i}</a>' for i in range(1,9))+'<a href="#shared">Roamers &amp; double</a></nav>'
    title=escape(data['title'])
    header=f'<header class="mast"><a href="index.html">← All enemy sets</a><a href="#top">Back to top ↑</a></header>'
    intro=f'<div class="intro"><p>Vesper Ossuary / Humanoid enemy set {slug[:2]}</p><h1>{title}</h1><p class="deck">{escape(data["thesis"])}</p></div>'
    mimic='<p class="intro-note">The shared mimic, '+escape(data['mimic'])+', has one local disguise per floor.</p>'
    mimic+=f' <a href="models/denizens/{slug[:2]}/skin.tga">MD3 skin</a>'
    ref=data.get('reference')
    if isinstance(ref,str):
        mimic+='<p class="studyref">Design reference · '+escape(ref)+'</p>'
    (BASE/f'{slug}.html').write_text(html_page(data['title'],f'<main id="top">{header}{intro}{nav}{mimic}'+'<figure class="lineup">'+image_tag(prefix+'collection.webp',data['title']+' silhouette comparison')+'</figure>'+''.join(panels+floors)+special+'</main>'))
    return f'<a class="set" href="{slug}.html">'+image_tag(painting,landmark+' concept painting')+f'<h2>{title}</h2><p>{escape(data["thesis"])}</p></a>'


def index(cards):
    body='<main><header class="mast"><span>Vesper Ossuary</span><span>Creature design studies</span></header><div class="intro"><h1>Humanoid denizens</h1><p class="deck">Twelve humanoid body-horror casts for an eight-floor descent. Watch the shoulders, hips and hands for the first sign of an attack. Each collection shows four sides of every resident, its movement and attack, and the mimic’s eight local disguises.</p><p><a href="humanoid-lineup.webp">Compare the twelve landmark silhouettes at common scale</a></p></div><div class="set-grid">'+''.join(cards)+'</div></main>'
    (BASE/'index.html').write_text(html_page('Humanoid denizens',body))


def overview(sources, fonts):
    width, height = 450, 337
    img = blanks((width*3, height*4+75))
    draw = ImageDraw.Draw(img)
    draw.text((18,17),'Humanoid denizens', font=fonts[0],fill=INK)
    draw.text((img.width-18,32),'VESPER OSSUARY  /  LANDMARK STUDIES',font=fonts[2],fill=TEXT,anchor='rm')
    for i,source in enumerate(sources):
        data=json.loads(source.read_text())
        x,y=(i%3)*width,75+(i//3)*height
        with Image.open(BASE/'paintings'/f'{i+1:02}.webp') as art:
            art.thumbnail((width-16, height-60))
            img.paste(art,(x+(width-art.width)//2,y+(height-60-art.height)//2))
        draw.text((x+10,y+height-54),data['title'],font=fonts[1],fill=INK)
        landmark=data['forms'][data['motion_study']['form']]['name']
        draw.text((x+10,y+height-27),landmark,font=fonts[2],fill=TEXT)
    img.save(BASE/'landmarks.webp',quality=90,method=4)


def humanoid_lineup(sources, raw, fonts):
    """Compare plan and profile on one ground plane at a single pixels-per-metre scale."""
    entries=[]
    for source in sources:
        d=json.loads(source.read_text())
        i=d['motion_study']['form']
        measure=json.loads((raw/f'{source.stem}-scale.json').read_text())[i]
        with Image.open(raw/f'{source.stem}-{i//6*6:02}.png') as rendered:
            pair=[]
            for column in (1,2):
                view=trim_cell(rendered,column,i%6)
                pair.append(view.crop(view.getchannel('A').getbbox()))
        entries.append((d['forms'][i]['name'],measure,pair))
    cell_w,cell_h,header=440,360,88
    # Account for the widest front/profile pair as well as standing height.
    ppm=min(min(240*measure['pixels_per_metre']/max(v.height for v in pair),
                380*measure['pixels_per_metre']/sum(v.width for v in pair))
            for _,measure,pair in entries)
    sheet=blanks((cell_w*3,header+cell_h*4))
    draw=ImageDraw.Draw(sheet)
    draw.text((20,13),'The human outline',font=fonts[0],fill=INK)
    draw.text((22,59),'TWELVE LANDMARKS  /  FRONT AND RIGHT PROFILE',font=fonts[2],fill=TEXT)
    draw.line((sheet.width-28-ppm,51,sheet.width-28,51),fill=INK,width=2)
    draw.text((sheet.width-28,26),'1 m',font=fonts[2],fill=INK,anchor='ra')
    for i,(name,measure,pair) in enumerate(entries):
        x=i%3*cell_w
        ground=header+i//3*cell_h+255
        factor=ppm/measure['pixels_per_metre']
        scaled=[v.resize((max(1,round(v.width*factor)),max(1,round(v.height*factor))),
                         Image.Resampling.LANCZOS) for v in pair]
        margin=(cell_w-sum(v.width for v in scaled)-20)//2
        draw.line((x+15,ground+1,x+cell_w-15,ground+1),fill=RULE)
        for v in scaled:
            sheet.paste(v,(x+margin,ground-v.height),v)
            margin+=v.width+20
        draw.text((x+16,ground+12),name,font=fonts[1],fill=INK)
        draw.text((x+16,ground+42),f"Posed height {measure['height']:.2f} m",font=fonts[2],fill=TEXT)
    sheet.save(BASE/'humanoid-lineup.webp',quality=90,method=4)


def casting_manifest(sources):
    output={'rules':{
        'locals_per_floor':4,'landmark_local_slot':4,
        'roamer_probability_after_visitor_draw':'1/6',
        'adjacent_visitor_probability_at_shared_threshold':'1/32',
        'adjacent_visitor_pool':'Non-landmark locals from the adjacent district; only the first or last encounter at a shared boundary.',
        'specials':{'doppelganger':'Mirror encounter','mimic':'Local container encounter'},
        'revisit':'Preserve the encounter slot draw.'},'sets':{}}
    for path in sources:
        d=json.loads(path.read_text())
        rows=d['forms']
        def member(i):
            return {'name':rows[i]['name'],'form':i+1}
        floors=[]
        for f,name in enumerate(d['floors']):
            floors.append({'floor':f+1,'name':name,'locals':[member(4*f+j) for j in range(4)],
                           'mimic_disguise':member(35+f)})
        output['sets'][path.stem]={'title':d['title'],'roamers':[member(32),member(33)],
                'doppelganger':member(34),'mimic':{'name':d['mimic']},'floors':floors}
    (BASE/'casting.json').write_text(json.dumps(output,indent=2,ensure_ascii=False)+'\n')



if __name__=='__main__':
    args=ArgumentParser(description=__doc__)
    args.add_argument('raw',type=Path)
    args.add_argument('--fonts',type=Path)
    opt=args.parse_args()
    fonts=[font(opt.fonts,k,size) for k,size in [('title',36),('body',20),('code',14)]]
    files=sorted((BASE/'sets').glob('*.json'))
    assert len(files)==12
    index([publish(f,opt.raw,fonts) for f in files])
    casting_manifest(files)
    overview(files,fonts)
    humanoid_lineup(files,opt.raw,fonts)
