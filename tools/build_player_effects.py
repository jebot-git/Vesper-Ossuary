"""Paint tracked weapon contact, release and charge flipbooks at first-person scale."""
import json
from math import cos, pi, sin
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

from attack_glyphs import ASH, BONE, CELL, emission, frame as paint

SIZE=512
ROOT=Path(__file__).resolve().parents[1]

# Width (m), life (s), orientation, frame rate, emission gain and foil count.
PRESETS = {
    'player_edge': (.29,.20,'swing_plane',20,.56,0),
    'player_point': (.18,.18,'velocity',22,.61,0),
    'player_blunt': (.23,.22,'camera',18,.48,3),
    'player_parry': (.24,.22,'guard_line',18,.75,3),
    'player_counter': (.28,.24,'swing_plane',17,.73,0),
    'player_cast': (.16,.16,'camera',25,.80,2),
    'player_loose': (.16,.20,'camera',20,.60,0),
    'player_focus': (.20,.24,'camera',17,.67,0),
    'player_catch': (.18,.25,'camera',16,.73,2),
    'player_rearm': (.11,.28,'camera',15,.48,0),
    'player_shot': (.24,1.2,'velocity',14,.83,0),
    'player_mark_direction': (.32,.55,'signed_view_axis',8,.68,0),
    'player_mark_inward': (.32,.55,'camera',8,.68,0),
}


def build():
    fx = ROOT/'effects'
    fx.mkdir(exist_ok=True)
    color = Image.new('RGBA',(SIZE,SIZE))
    glow = Image.new('L',(SIZE,SIZE))
    cards = {}
    for row,sprite in enumerate([*PRESETS,'foil']):
        rects = []
        drawn = set()
        for i in range(4):
            cell = paint(sprite,i)
            drawn.add(cell.tobytes())
            bounds = cell.getbbox()
            assert bounds and min(bounds[0],bounds[1],CELL-bounds[2],CELL-bounds[3]) >= 4,(sprite,bounds)
            if sprite in ('player_catch','player_focus','player_loose','player_cast'):
                assert cell.getchannel('A').getpixel((32,32)) == 0,(sprite,'occluded sight')
            if sprite.startswith('player_mark_'):
                assert not cell.getchannel('A').crop((27,27,37,37)).getbbox(),(sprite,'covered weak point')
            mask = emission(cell)
            assert mask.getbbox() and all(not light or a for light,a in zip(mask.tobytes(),cell.getchannel('A').tobytes())),sprite
            x, y = (row%2*4+i)*CELL,row//2*CELL
            rects.append([x,y,CELL,CELL])
            color.paste(cell,(x,y))
            glow.paste(mask,(x,y))
        assert len(drawn)==4,sprite
        cards[sprite] = {'framesPx':rects,'playback':'loop' if sprite in ('player_shot','player_mark_direction','player_mark_inward','foil') else 'once',
                         'fps':PRESETS[sprite][3] if sprite in PRESETS else 16}
    presets = {}
    for name,(size,life,orientation,_,gain,count) in PRESETS.items():
        burst = []
        if count:
            burst.append({'sprite':'foil','count':count,'diameterM':.076,'lifeS':.18,
                          'speedMps':.42,'gravityMps2':1.5,'spreadDeg':65,'emissionGain':.35})
        presets[name] = {'sprite':name,'diameterM':round(size*1.48,3),'lifeS':life,'orientation':orientation,
                         'emissionGain':gain,'burst':burst}
    # A rectangular atlas stops after the last occupied row; reserve the
    # same existing combat pools when both manifests are used in one scene.
    atlas_height = (len(cards)+1)//2*CELL
    color = color.crop((0,0,SIZE,atlas_height))
    glow = glow.crop((0,0,SIZE,atlas_height))
    color.save(fx/'player-atlas.png',optimize=True)
    glow.save(fx/'player-emission.png',optimize=True)
    data = {'version':1,'atlas':'player-atlas.png','emissionAtlas':'player-emission.png',
            'atlasSizePx':[SIZE,atlas_height],'uvOrigin':'top-left','pivot':[.5,.5],
            'limits':{'maxProjectileQuads':32,'maxCueQuads':16,'maxTransientQuads':32},
            'sprites':cards,'presets':presets}
    (fx/'player.json').write_text(json.dumps(data,indent=2)+'\n')
    preview(color,data)


def preview(atlas,data):
    draw_scale = 295
    cell_w,cell_h = 194,126
    cols = 4
    rows = (len(data['presets'])+cols)//cols
    header = 43
    width,height = cell_w*cols,header+cell_h*rows
    font = ImageFont.load_default_imagefont()
    labels = ['Edge sweep','Point stroke','Blunt contact','Guard met','Counterstroke','Cast release',
              'Crossbow release','Relic release','Caught bolt','Rearm','Ordinary shot','Directional cut mark',
              'Inward thrust mark']
    frames = []
    static = Image.new('RGB',(width,height),'#16171c')
    for tick in range(32):
        page = Image.new('RGB',(width,height),'#16171c')
        pen = ImageDraw.Draw(page)
        pen.text((14,8),'VESPER OSSUARY   /   TRACKED WEAPON EFFECTS',font=font,fill=BONE)
        pen.text((14,24),'Half-speed playback. All cues share the same scale.',font=font,fill=ASH)
        for i,(name,recipe) in enumerate(data['presets'].items()):
            cx = (i%cols)*cell_w
            cy = header+(i//cols)*cell_h
            ox,oy = cx+cell_w//2,cy+72
            pen.rectangle((cx+3,cy+2,cx+cell_w-3,cy+cell_h-2),fill='#28262c')
            pen.text((cx+10,cy+10),labels[i],font=font,fill=BONE)
            # Hold onset briefly so the reset is distinguishable from a second burst.
            age = (tick-3)/60
            def stamp(sprite,x,y,metres,seconds):
                card = data['sprites'][sprite]
                idx = int(seconds*card['fps'])
                idx = idx%4 if card['playback']=='loop' else min(idx,3)
                u,v,w,h = card['framesPx'][idx]
                px = max(1,round(metres*draw_scale))
                im = atlas.crop((u,v,u+w,v+h)).resize((px,px),Image.Resampling.NEAREST)
                page.paste(im,(round(x-px/2),round(y-px/2)),im)
            if 0<=age<recipe['lifeS']:
                stamp(name,ox,oy,recipe['diameterM'],age)
            for burst in recipe['burst']:
                if 0<=age<burst['lifeS']:
                    for n in range(burst['count']):
                        u=(n+.5)/burst['count']
                        angle=2*pi*(n+.2)/burst['count']
                        axial=1-u*(1-cos(burst['spreadDeg']*pi/180))
                        radial=(1-axial**2)**.5
                        x=radial*cos(angle)*burst['speedMps']*age
                        y=axial*burst['speedMps']*age-.5*burst['gravityMps2']*age**2
                        stamp(burst['sprite'],ox+x*draw_scale,oy-y*draw_scale,burst['diameterM'],age)
        x,y=cell_w*(cols-1)+18,header+(rows-1)*cell_h+54
        pen.line((x,y,x+.2*draw_scale,y),fill=BONE,width=2)
        pen.text((x,y+8),'0.20 m',font=font,fill=BONE)
        if tick==7:
            static = page.copy()
        frames.append(page)
    review = ROOT/'review'
    review.mkdir(exist_ok=True)
    static.save(review/'player-effects.png',optimize=True)
    palette = static.quantize(colors=128)
    indexed = [im.quantize(palette=palette,dither=Image.Dither.NONE) for im in frames]
    indexed[0].save(review/'player-effects.gif',save_all=True,append_images=indexed[1:],
                    duration=[30,30,40]*10+[30,30],loop=0,optimize=False)


if __name__=='__main__':
    build()
