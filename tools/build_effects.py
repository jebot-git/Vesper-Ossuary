"""Draw the ossuary combat flipbooks, emission masks and metre-scale particle recipes."""
from math import cos, pi, sin
from pathlib import Path
import json

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
CELL = 64
SIZE = 512
INK = '#201c2b'
OX = '#813544'
SCARLET = '#ef6a64'
GOLD = '#e6ae61'
CREAM = '#fff0c5'
JADE = '#4da7a0'
ICE = '#baf9df'
SMOKE = '#826f76'
LILAC = '#c4aab8'


def polar(radius, angle):
    a = angle*pi/180
    return (round(32+radius*cos(a)), round(32+radius*sin(a)))


def frame(sprite, f):
    image = Image.new('RGBA', (CELL, CELL))
    d = ImageDraw.Draw(image)

    def line(points, color, width=2):
        d.line(points, fill=color, width=width, joint='curve')

    def shape(points, fill, outline=INK):
        d.polygon(points, fill=fill)
        if outline:
            line([*points, points[0]], outline, 2)

    def arc(radius, start, stop, color, width=2):
        d.arc((32-radius, 32-radius, 32+radius, 32+radius), start, stop,
              fill=color, width=width)

    if sprite == 'tell_guard':
        # Two bone-white bevels converge on the tracked guard line.
        v = 4-f
        shape([(7,35+v),(16,28+v),(24,28+v),(16,34+v),(19,37+v)], GOLD)
        shape([(57,28-v),(49,35-v),(40,35-v),(48,29-v),(45,26-v)], GOLD)
        line([(10,34),(52,29)], CREAM, 3)
        line([(25,25),(28,21),(36,21),(39,24)], OX, 2)
        line([(25,39),(28,42),(36,42),(39,38)], OX, 2)
    elif sprite == 'tell_dodge':
        for j, y in enumerate((43,30,17)):
            top = y-f
            shape([(13,top+7),(32,top-5),(51,top+7),(49,top+12),
                   (32,top+3),(15,top+12)], SCARLET if j==1 else GOLD)
            line([(17,top+6),(32,top-3),(47,top+6)], CREAM)
    elif sprite == 'tell_volley':
        # A three-pronged fan opens over a boss-shaped emitter socket.
        for a in (-118-f*4,-90,-62+f*4):
            shape([polar(8,a-12),polar(23+f,a-6),polar(26,a),polar(19,a+8),
                   polar(8,a+12)], GOLD)
        arc(13,0,180,SCARLET,4)
        arc(9,0,180,CREAM,2)
        shape([(27,34),(32,29),(37,34),(32,40)], OX)
    elif sprite == 'bolt_catch':
        # The central hole is intentionally open in every rotation.
        radius = (17,18,17,16)[f]
        for i in range(4):
            a=i*90-45+f*5
            shape([polar(radius+6,a),polar(radius-1,a+20),polar(radius,a+40),
                   polar(radius-6,a+34),polar(radius-6,a+5)], JADE)
            arc(radius+1,a+10,a+54,ICE,3)
        arc(11,0,359,GOLD,2)
    elif sprite == 'bolt_hazard':
        for i in range(3):
            a=-90+i*120+f*30
            shape([polar(24,a),polar(10,a+34),polar(14,a+75),
                   polar(6,a+85),polar(8,a-42)], SCARLET)
        shape([polar(11,f*30-90+i*120) for i in range(3)], GOLD)
        shape([polar(5,f*30-90+i*120) for i in range(3)], CREAM, None)
    elif sprite == 'bolt_return':
        k=(0,2,3,1)[f]
        shape([(32,7),(45+k,30),(37,40),(32,55),(28,40),(19-k,30)], JADE)
        shape([(32,10),(38,30),(32,43),(26,30)], CREAM, None)
        line([(16,39-k),(21,43),(23,47+k)], GOLD)
        line([(48,39-k),(43,43),(41,47+k)], GOLD)
    elif sprite == 'weapon_release':
        reach=(12,24,17,11)[f]
        for a in (-90,-20,50,130,200):
            shape([polar(5,a-25),polar(reach,a),polar(4,a+30)],GOLD)
        arc(5+3*f,0,359,CREAM if f<2 else OX,2)
        if f<3:
            d.ellipse((28,28,36,36), fill=CREAM)
    elif sprite == 'melee_arc':
        a=-140+f*30
        rim=[polar(25,a+i*8) for i in range(16)]
        back=[polar(24-(i//3),a+i*8) for i in reversed(range(16))]
        shape(rim+back,GOLD,None)
        line(rim[-7:],CREAM,3)
        arc(17,a+55,a+122,SCARLET,2)
    elif sprite == 'dodge_wake':
        for j in range(3):
            x=12+j*9+f*2
            shape([(x,46-j*3),(x+6,34-j),(x+9,20-j*2),
                   (x+11,28-j),(x+9,38-j),(x+4,44-j)],SMOKE if j==0 else JADE)
            line([(x+4,40-j),(x+8,32-j)],LILAC)
    elif sprite == 'tackle_dust':
        for side in (-1,1):
            for j in range(3):
                x=32+side*(5+j*5+f*2)
                y=41-j*3-f*2
                size=6-j//2
                shape([(x-size,y),(x-size+1,y-size),(x+2,y-size-2),
                       (x+size,y-3),(x+size,y+2),(x,y+4)],SMOKE)
                line([(x-size+1,y-2),(x-1,y-size),(x+2,y-size)],LILAC)
        line([(14-f,46),(23,44),(28,45)],GOLD)
        line([(36,45),(43,43),(50+f,45)],GOLD)
    elif sprite == 'stagger_break':
        # A snapped wax seal splits outwards; the missing centre denotes guard break.
        for i in range(5):
            a=72*i-112
            r=13+f*3
            shape([polar(r,a),polar(r+4,a+18),polar(r+3,a+45),
                   polar(r-2,a+48),polar(r-6,a+23)], SCARLET)
            line([polar(r+1,a+5),polar(r+4,a+20)],CREAM)
        line([(26-f,24),(24-f,30),(29-f,35)],GOLD)
        line([(35+f,28),(39+f,33),(36+f,41)],GOLD)
    elif sprite == 'counter_open':
        # Four outward-opening square corners leave the actual weak point visible.
        r=13+(0,3,5,2)[f]
        for sx,sy in ((-1,-1),(-1,1),(1,-1),(1,1)):
            def corner(dx,dy):
                return (32+dx*sx,32+dy*sy)
            line([corner(r-8,r+1),corner(r+1,r+1),corner(r+1,r-8)],INK,6)
            line([corner(r-8,r),corner(r,r),corner(r,r-8)],ICE,3)
            line([corner(r+2,r+2),corner(r+5,r+5)],GOLD)
    elif sprite == 'intercept_spark':
        for i in range(6):
            a=-90+i*60
            inner=4+4*f
            outer=min(24,inner+7+(i%2)*3)
            shape([polar(inner,a-10),polar(outer,a),polar(inner,a+11)],ICE,None)
        arc(6+f*4,18,95,JADE,3)
        arc(6+f*4,198,275,JADE,3)
    elif sprite == 'weakpoint_hit':
        for i in range(4):
            a=-90+90*i
            shape([polar(5+f*3,a-27),polar(15+f*3,a),
                   polar(6+f*3,a+27)],CREAM,None)
        for i in range(4):
            arc(7+f*4,90*i+11,90*i+55,GOLD,3)
    elif sprite == 'chip':
        shape([polar(r,a+25*f) for r,a in ((11,-112),(6,-6),(9,80),(6,172))], LILAC)
        line([polar(10,-112+25*f),polar(6,-6+25*f)],CREAM)
    elif sprite == 'cinder':
        a=f*8
        shape([polar(r,t+a) for r,t in ((12,-90),(4,3),(8,90),(3,175))],GOLD)
        line([polar(7,-90+a),polar(3,90+a)],CREAM)
    else:
        raise ValueError(sprite)
    assert image.getbbox() is not None
    return image


# Sprite width in metres, lifetime in seconds, anchor orientation, playback speed,
# emission gain and optional secondary particles. Collision belongs to gameplay.
RECIPES = {
    'tell_guard': (.50,.72,'guard_line',7,.65,None),
    'tell_dodge': (.47,.80,'dodge_direction',7,.65,None),
    'tell_volley': (.45,.75,'camera',7,.68,None),
    'bolt_catch': (.44,2.4,'camera',10,.90,None),
    'bolt_hazard': (.48,2.4,'camera',9,.85,None),
    'bolt_return': (.41,1.5,'velocity',12,.95,None),
    'weapon_release': (.32,.20,'camera',20,.90,('cinder',3,.07,.18,.48,.3)),
    'melee_arc': (.67,.24,'swing_plane',17,.58,None),
    'dodge_wake': (.42,.32,'velocity',13,.12,None),
    'tackle_dust': (.60,.38,'camera_upright',11,0,('chip',4,.09,.32,.65,2.4)),
    'stagger_break': (.51,.38,'camera',11,.54,('chip',3,.10,.28,.52,1.8)),
    'counter_open': (.39,.68,'camera',8,.68,None),
    'intercept_spark': (.38,.24,'camera',17,.95,('cinder',3,.06,.19,.80,.3)),
    'weakpoint_hit': (.42,.26,'camera',16,.88,('cinder',4,.07,.22,.75,.5)),
}
LOOPS = {'bolt_catch','bolt_hazard','bolt_return','counter_open','chip','cinder'}


def emission(image):
    # Select only the painted hot highlights; keep the silhouette outlines dark.
    weights={CREAM:255,ICE:226,GOLD:118,SCARLET:78,JADE:40}
    keys={tuple(bytes.fromhex(code[1:]))+(255,):w for code,w in weights.items()}
    pixels=image.load()
    return Image.frombytes('L',image.size,bytes(keys.get(pixels[x,y],0)
                                               for y in range(image.height) for x in range(image.width)))


def build():
    out=ROOT/'effects'
    out.mkdir(exist_ok=True)
    atlas=Image.new('RGBA',(SIZE,SIZE))
    mask=Image.new('L',(SIZE,SIZE))
    cards={}
    presets={}
    for row,name in enumerate([*RECIPES,'chip','cinder']):
        rects=[]
        drawn=set()
        for i in range(4):
            cell=frame(name,i)
            drawn.add(cell.tobytes())
            bounds=cell.getbbox()
            assert min(bounds[0],bounds[1],CELL-bounds[2],CELL-bounds[3])>=4,(name,i,bounds)
            x=((row%2)*4+i)*CELL
            y=(row//2)*CELL
            atlas.paste(cell,(x,y))
            mask.paste(emission(cell),(x,y))
            rects.append([x,y,CELL,CELL])
        assert len(drawn)==4, (name,'repeated sprite frame')
        cards[name]={'framesPx':rects,'playback':'loop' if name in LOOPS else 'once',
                     'fps':RECIPES[name][3] if name in RECIPES else 12}
    for name,(size,life,orientation,_,glow,secondary) in RECIPES.items():
        burst=[]
        if secondary:
            chip,count,width,duration,speed,gravity=secondary
            burst.append({'sprite':chip,'count':count,'diameterM':width,'lifeS':duration,
                          'speedMps':speed,'gravityMps2':gravity,'spreadDeg':65,
                          'emissionGain':.65 if chip=='cinder' else 0})
        presets[name]={'sprite':name,'diameterM':size,'lifeS':life,
                       'orientation':orientation,'emissionGain':glow,'burst':burst}
    atlas.save(out/'combat-atlas.png',optimize=True)
    mask.save(out/'combat-emission.png',optimize=True)
    data={'version':1,'atlas':'combat-atlas.png','emissionAtlas':'combat-emission.png',
          'atlasSizePx':[SIZE,SIZE],'uvOrigin':'top-left','pivot':[.5,.5],
          'limits':{'maxProjectileQuads':32,'maxCueQuads':16,'maxTransientQuads':32},
          'sprites':cards,'presets':presets}
    (out/'combat.json').write_text(json.dumps(data,indent=2)+'\n')
    review(atlas,cards)
    preview(atlas,data)


def review(atlas,cards):
    font=ImageFont.load_default_imagefont()
    bg=Image.new('RGB',(848,702),'#19191f')
    pen=ImageDraw.Draw(bg)
    pen.text((20,12),'VESPER OSSUARY   /   ATTACK EFFECTS',fill='#efdfcc',font=font)
    pen.text((20,32),'Four frames per sprite. Rows read left to right.',fill='#c5afa3',font=font)
    for index,(name,card) in enumerate(cards.items()):
        left=16+(index%2)*420
        top=56+(index//2)*80
        pen.rectangle((left,top,left+407,top+74),fill='#312d36')
        pen.text((left+8,top+31),name.replace('_',' '),font=font,fill='#eee1cf')
        for j,(x,y,w,h) in enumerate(card['framesPx']):
            img=atlas.crop((x,y,x+w,y+h))
            bg.paste(img,(left+136+64*j,top+5),img)
    bg.save(ROOT/'review'/'combat-effects.png',optimize=True)


def preview(atlas,data):
    """Orthographic particle preview. One simulated second is two playback seconds."""
    pixels_per_metre=160
    desk='#211f27'
    floor='#454047'
    font=ImageFont.load_default_imagefont()
    frames=[]
    for frame_number in range(40):
        now=frame_number/40
        sheet=Image.new('RGB',(714,651),'#17171c')
        pen=ImageDraw.Draw(sheet)
        pen.text((12,8),'VESPER OSSUARY   /   COMBAT EFFECTS IN MOTION',font=font,fill=CREAM)
        pen.text((12,26),'Half speed. Bursts use the shipped particle counts, sizes and lifetimes.',font=font,fill=LILAC)
        for slot,(name,preset) in enumerate(data['presets'].items()):
            left=5+(slot%3)*236
            top=48+(slot//3)*120
            pen.rectangle((left,top,left+231,top+115),fill=desk)
            ox=left+115
            oy=top+67
            pen.line((left+12,oy,left+219,oy),fill=floor)
            pen.text((left+8,top+7),name.replace('_',' '),font=font,fill='#f2e5d0')
            def stamp(sprite,x,y,size,age):
                card=data['sprites'][sprite]
                n=int(age*card['fps'])
                n=n%4 if card['playback']=='loop' else min(n,3)
                u,v,w,h=card['framesPx'][n]
                side=max(1,round(size*pixels_per_metre))
                icon=atlas.crop((u,v,u+w,v+h)).resize((side,side),Image.Resampling.NEAREST)
                sheet.paste(icon,(round(x-side/2),round(y-side/2)),icon)
            if now<preset['lifeS']:
                stamp(preset['sprite'],ox,oy,preset['diameterM'],now)
            for burst in preset['burst']:
                if now>=burst['lifeS']:
                    continue
                for i in range(burst['count']):
                    # A filled cone about the event normal. Local up is the
                    # normal in this orthographic preview. Depth travels off-sheet.
                    azimuth=2*pi*(i+.25)/burst['count']
                    u=(i+.5)/burst['count']
                    half_angle=burst['spreadDeg']*pi/180
                    axial=1-u*(1-cos(half_angle))
                    radial=(1-axial**2)**.5
                    speed=burst['speedMps']
                    x=now*speed*radial*cos(azimuth)
                    y=now*speed*axial-.5*burst['gravityMps2']*now**2
                    stamp(burst['sprite'],ox+x*pixels_per_metre,oy-y*pixels_per_metre,
                          burst['diameterM'],now)
        pen.line((514,593,594,593),fill=CREAM,width=2)
        pen.text((514,601),'0.50 metres',font=font,fill=CREAM)
        frames.append(sheet)
    palette_source=Image.new('RGB',(SIZE,SIZE+2))
    palette_source.paste(atlas.convert('RGB'),(0,0))
    for i,color in enumerate(('#17171c',desk,floor,'#f2e5d0',CREAM,LILAC)):
        palette_source.putpixel((i,SIZE),tuple(bytes.fromhex(color[1:])))
    palette=palette_source.quantize(colors=128)
    indexed=[f.quantize(palette=palette,dither=Image.Dither.NONE) for f in frames]
    indexed[0].save(ROOT/'review'/'combat-particles.gif',save_all=True,
                    append_images=indexed[1:],duration=50,loop=0,optimize=False)


if __name__=='__main__':
    build()
