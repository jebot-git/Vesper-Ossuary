"""Typeset the external field manual using its Markdown chapters and the live equipment catalogues."""
from pathlib import Path
from xml.sax.saxutils import escape
import json
import re

from reportlab.lib.colors import HexColor
from reportlab.lib.pagesizes import A4
from reportlab.lib.styles import ParagraphStyle
from reportlab.lib.utils import ImageReader
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.pdfgen.canvas import Canvas
from reportlab.platypus import Paragraph

ROOT = Path(__file__).resolve().parents[1]
W, H = A4
M, SPAN = 48, W-96
INK, MUTED, RULE, RED = [HexColor(x) for x in ('#231e1b', '#61564f', '#c9bdae', '#7b3639')]
source = (ROOT/'player/field-manual.md').read_text()
parts = re.split(r'^## (.+)$', source, flags=re.M)
SECTIONS = {title: body.strip() for title, body in zip(parts[1::2], parts[2::2])}
# Embed the typefaces so the booklet reads consistently on a headset PDF viewer.
for family, filename in (('FieldSerif','LiberationSerif'),('FieldSans','LiberationSans')):
    for style in ('Regular','Bold'):
        path=next(Path('/usr/share/fonts').rglob(f'{filename}-{style}.ttf'))
        pdfmetrics.registerFont(TTFont(f'{family}-{style}',str(path)))
    pdfmetrics.registerFontFamily(f'{family}-Regular',normal=f'{family}-Regular',bold=f'{family}-Bold')
BOOK = Canvas(str(ROOT/'player/field-manual.pdf'), pagesize=A4, pageCompression=1, invariant=1, initialFontName='FieldSans-Regular')
BOOK.setTitle('Vesper Ossuary | Field manual')
BOOK.setAuthor('Vesper Ossuary')
STYLE = ParagraphStyle('body',fontName='FieldSerif-Regular',fontSize=13,leading=18,textColor=INK)
styles = {'melee': 'Melee weapons', 'ranged': 'Ranged weapons'}
page = 0


def label(x,y,text,size=9,colour=MUTED,font='FieldSans-Regular'):
    BOOK.setFont(font,size); BOOK.setFillColor(colour); BOOK.drawString(x,y,text)


def start(title, section):
    global page
    page += 1
    BOOK.bookmarkPage(f'p{page}'); BOOK.addOutlineEntry(title, f'p{page}')
    label(M,H-42,'VESPER OSSUARY',11,RED,'FieldSans-Bold')
    BOOK.setFillColor(MUTED); BOOK.setFont('FieldSans-Regular',10)
    BOOK.drawRightString(W-M,H-42,'Field manual   /   '+section)
    BOOK.setStrokeColor(RULE); BOOK.line(M,H-54,W-M,H-54)
    label(M,H-99,title,30,INK,'FieldSerif-Bold')
    BOOK.line(M,42,W-M,42)
    label(M,26,'Vesper Ossuary  /  Field edition 0.23')
    BOOK.drawRightString(W-M,26,str(page))
    return H-124


def para(text,x,y,width=SPAN):
    content=re.sub(r'\*\*(.+?)\*\*',r'<b>\1</b>',escape(text.replace('•','/')))
    block=Paragraph(content,STYLE)
    _,height=block.wrap(width,H)
    block.drawOn(BOOK,x,y-height)
    return y-height-12


def paragraphs(text,y):
    for block in text.split('\n\n'):
        y=para(block,M,y)
    return y


def picture(path,x,y,width,max_height):
    img=ImageReader(str(path)); iw,ih=img.getSize()
    scale=min(width/iw,max_height/ih)
    w,h=iw*scale,ih*scale
    BOOK.drawImage(img,x+(width-w)/2,y-h,w,h,mask='auto')
    return y-h-18


def finish(y):
    if y<45: raise ValueError(f'Content overflows page {page} by {45-y:.0f} pt')
    BOOK.showPage()


def table(titles, rows, widths, y, row_height=26):
    xs=[M]
    for width in widths: xs.append(xs[-1]+width)
    BOOK.setFillColor(RED); BOOK.rect(M,y-18,SPAN,20,fill=1,stroke=0)
    for x,txt in zip(xs,titles): label(x+4,y-11,txt,8,HexColor('#ffffff'),'FieldSans-Bold')
    y-=18
    for n,row in enumerate(rows):
        if n%2==0:
            BOOK.setFillColor(HexColor('#f2eee8')); BOOK.rect(M,y-row_height,SPAN,row_height,fill=1,stroke=0)
        for col,(x,txt,width) in enumerate(zip(xs,row,widths)):
            txt=str(txt)
            font='FieldSans-Bold' if col==0 else 'FieldSans-Regular'
            size=9
            while BOOK.stringWidth(txt,font,size)>width-8: size-=.2
            if size<7: raise ValueError(f'Cell too dense: {txt}')
            label(x+4,y-row_height/2-3,txt,size,INK,font)
        y-=row_height
    return y


def load(path): return json.loads((ROOT/path).read_text())


def main():
    y=start('Reading your hands','The champion')
    y=picture(ROOT/'review/champion-complexion.jpg',M,y,SPAN,260)
    finish(paragraphs(SECTIONS['Reading your hands'],y))
    y=start('Wearing and carrying','Equipment')
    y=picture(ROOT/'review/inventory-readout.jpg',M,y,SPAN,238)
    finish(paragraphs(SECTIONS['Wearing and carrying'],y))
    inventory={
        'Purse of grey salt':'items/salt_purse','Mercy Phial':'mercy_phial','Suture spool':'items/suture_spool',
        'Pilgrim lantern':'items/pilgrim_lantern','Vigil incense':'items/incense_cone'}
    for title in ('Supplies and treatment','Light and navigation'):
        y=start(title,'Item guide')-14
        entries=re.split(r'^### (.+)$', SECTIONS[title], flags=re.M)
        for name,body in zip(entries[1::2],entries[2::2]):
            picture(ROOT/'icons'/(inventory[name]+'.png'),M,y,104,104)
            label(M+126,y-18,name,20,INK,'FieldSerif-Bold')
            bottom=para(body.strip(),M+126,y-34,SPAN-126)
            y=min(y-142,bottom)-18
            BOOK.setStrokeColor(RULE); BOOK.line(M,y,W-M,y); y-=20
        finish(y)
    y=start('Reading the wards','Exploration')
    finish(paragraphs(SECTIONS['Reading the wards'],y))
    y=start('Melee and projectiles','Combat')
    y=picture(ROOT/'review/rhythm-combat.jpg',M,y,SPAN,180)
    finish(paragraphs(SECTIONS['Melee and projectiles'],y))
    y=start('Repairs and provisions','Equipment')
    for column,(key,title) in enumerate((('sharpening_stone','Sharpening stone'),('armour_patchwork','Armour patchwork'))):
        x=M+column*SPAN/2
        picture(ROOT/'icons/items'/(key+'.png'),x,y,SPAN/2,108)
        BOOK.setFillColor(INK); BOOK.setFont('FieldSerif-Bold',13)
        BOOK.drawCentredString(x+SPAN/4,y-128,title)
    y=paragraphs(SECTIONS['Repairs and provisions'],y-153)
    finish(picture(ROOT/'review/service-rooms.jpg',M,y,SPAN,135))
    y=start('Firearms and loading','Combat')
    y=paragraphs(SECTIONS['Firearms and loading'],y)
    y=para('Waist pockets, from your left to your right',M,y)
    for i,(name,colour) in enumerate((('Plain','#ad863c'),('Heavy','#768798'),('Cinder','#d86526'),('Bile','#608d43'),('Aether','#8c65aa'))):
        x=M+(i+.5)*SPAN/5
        BOOK.setFillColor(HexColor('#594131'));BOOK.roundRect(x-20,y-32,40,30,7,stroke=0,fill=1)
        BOOK.setFillColor(HexColor(colour));BOOK.rect(x-11,y-21,22,7,stroke=0,fill=1)
        BOOK.setFillColor(INK);BOOK.setFont('FieldSans-Bold',10);BOOK.drawCentredString(x,y-48,name)
    finish(y-54)
    y=start('Opening and clearing a weapon','Combat')
    finish(paragraphs(SECTIONS['Opening and clearing a weapon'],y))
    y=start('The descent','Exploration')
    finish(paragraphs(SECTIONS['The descent'],y))

    roster=load('review/catalog.json')
    profiles=load('combat/player-weapons.json')['weapons']
    balance=load('combat/balance.json')
    for role,title in styles.items():
        weapons=sorted((p.get('displayName',roster[k]['name']),k,p) for k,p in profiles.items()
                       if p['role']==role and p.get('available',True))
        for first in range(0,len(weapons),17):
            batch=weapons[first:first+17]
            y=start(title,'Equipment tables')
            if role=='melee':
                y=para('Match the grip to the hilt. Use the strike to wear down guard, then attack the marked opening. Power is the base value before strength, practice, resistance and swing quality.',M,y)
                cols=('Weapon','Grip','Element','Power','Guard')
                widths=(150,170,65,52,SPAN-437)
                rows=[]
                for name,k,p in batch:
                    a=balance['weapons'][k]['actions']['strike']
                    rows.append((name,p['gripStyle'],a['damageType'].capitalize(),a['power'],a['guardPressure']))
            else:
                y=para('Capacity counts every shot in the weapon. Spin indicates an eligible one-handed pistol. Single-shot power in this table includes its damage bonus. A relic shot can also cost mana.',M,y)
                cols=('Weapon','Family','Action','Element','Rounds','Power','Mana')
                widths=(146,68,105,60,45,40,SPAN-464)
                rows=[]
                for name,k,p in batch:
                    feed=p['feed'];a=balance['weapons'][k]['actions']['fire']
                    action=feed['working'].capitalize()+(' / spin' if feed['spinCock'] else '')
                    rows.append((name,p['family'].capitalize(),action,a['damageType'].capitalize(),feed['capacity'],a['power'],a['mana']))
            finish(table(cols,rows,widths,y))
    sets=load('armour/catalog.json')['sets']
    ordered=sorted((k for k in sets if sets[k].get('available',True)),key=lambda k:sets[k]['name'])
    for first in range(0,len(ordered),16):
        y=start('Armour by region','Equipment tables')
        y=para('The four region columns give physical protection as a percentage for that piece. Wear the piece on the indicated region. The final column gives the strongest elemental or poison ward on the body piece.',M,y)
        rows=[]
        for key in ordered[first:first+16]:
            entry=balance['armour'][key]; pieces=entry['pieces']
            defence=pieces['body']['defence']
            ward=max(('magic','fire','poison'),key=lambda w:defence[w])
            rows.append((sets[key]['name'],entry['weightClass'].capitalize(),
                         *(pieces[s]['defence']['physical'] for s in ('head','body','arms','legs')),
                         f'{ward.capitalize()} {defence[ward]}%'))
        finish(table(('Set','Class','Head','Body','Arms','Legs','Body ward'),rows,(147,55,47,47,47,47,SPAN-390),y))
    BOOK.save()


if __name__=='__main__': main()
