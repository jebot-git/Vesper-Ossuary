"""Draw the ossuary combat flipbooks, emission masks and metre-scale particle recipes."""
from math import cos, pi, sin
from pathlib import Path
import json

from PIL import Image, ImageDraw, ImageFont

from attack_glyphs import ASH, BONE, CELL, emission, frame

ROOT = Path(__file__).resolve().parents[1]

SIZE = 512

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
            burst.append({'sprite':chip,'count':count,'diameterM':round(width*1.38,3),'lifeS':duration,
                          'speedMps':speed,'gravityMps2':gravity,'spreadDeg':65,
                          'emissionGain':.65 if chip=='cinder' else 0})
        presets[name]={'sprite':name,'diameterM':round(size*1.28,3),'lifeS':life,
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
        pen.text((12,8),'VESPER OSSUARY   /   COMBAT EFFECTS IN MOTION',font=font,fill=BONE)
        pen.text((12,26),'Half speed. Bursts use the shipped particle counts, sizes and lifetimes.',font=font,fill=ASH)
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
        pen.line((514,593,594,593),fill=BONE,width=2)
        pen.text((514,601),'0.50 metres',font=font,fill=BONE)
        frames.append(sheet)
    palette_source=Image.new('RGB',(SIZE,SIZE+2))
    palette_source.paste(atlas.convert('RGB'),(0,0))
    for i,color in enumerate(('#17171c',desk,floor,'#f2e5d0',BONE,ASH)):
        palette_source.putpixel((i,SIZE),tuple(bytes.fromhex(color[1:])))
    palette=palette_source.quantize(colors=128)
    indexed=[f.quantize(palette=palette,dither=Image.Dither.NONE) for f in frames]
    indexed[0].save(ROOT/'review'/'combat-particles.gif',save_all=True,
                    append_images=indexed[1:],duration=50,loop=0,optimize=False)


if __name__=='__main__':
    build()
