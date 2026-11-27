"""Paint tracked weapon contact, release and charge flipbooks at first-person scale."""
import json
from math import cos, pi, sin
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

from build_effects import CELL, SIZE, CREAM, GOLD, ICE, INK, JADE, LILAC, OX, emission, polar

ROOT = Path(__file__).resolve().parents[1]


def paint(sprite, frame):
    cell = Image.new('RGBA', (CELL, CELL))
    pen = ImageDraw.Draw(cell)

    def stroke(points, color, width):
        pen.line(points, fill=color, width=width, joint='curve')

    def rim(points, surface, edge=INK):
        pen.polygon(points,fill=surface)
        if edge:
            stroke([*points, points[0]],edge,2)

    def bead(x,y,r,fill):
        rim([(x,y-r),(x+r,y),(x,y+r),(x-r,y)],fill)

    f = frame
    if sprite == 'player_edge':
        # A narrow split ribbon follows the tracked outer edge.
        a = 128+16*f
        arc = [polar(25,a+i*8) for i in range(15)]
        inner = [polar(25-i*.43,a+i*8) for i in range(14,-1,-1)]
        rim(arc+inner,GOLD,None)
        stroke(arc[6:],CREAM,2)
        for sweep in (55,82,103):
            fin=[polar(23,a+sweep),polar(15,a+sweep+14),polar(18,a+sweep+21),polar(23,a+sweep+9)]
            rim(fin,JADE)
            stroke(fin[:2],ICE,2)
        bead(*polar(20,a+115),3,CREAM)
    elif sprite == 'player_point':
        # Parallel engraving scratches part around the fast tip.
        y = 18-3*f
        for side in (-1,1):
            x = 32+side*(6+f)
            rim([(x,y),(x+side*3,y+10),(x+side*2,y+26),
                 (x-side,y+17)],ICE,None)
            stroke([(x+side*5,y+12),(x+side*7,y+22)],GOLD,2)
        rim([(32,y-2),(35,y+7),(32,y+14),(29,y+7)],CREAM)
    elif sprite == 'player_blunt':
        # Hinged plates and a compressed horizontal shock line.
        for side in (-1,1):
            x = 32+side*(3+3*f)
            poly = [(x,30-f),(x+side*7,25-f),(x+side*12,27-f),
                    (x+side*9,31-f),(x+side*3,33-f)]
            rim(poly,OX)
            stroke(poly[:3],GOLD,2)
            stroke([(x+side*3,37+f),(x+side*8,39+f)],LILAC,2)
        width = (9,23,17,8)[f]
        stroke([(32-width,32),(32+width,32)],CREAM,3)
    elif sprite == 'player_parry':
        # The guard meet throws two mirrored showers along the blocking axis.
        reach = 9+f*4
        for side in (-1,1):
            rim([(32+side*5,31),(32+side*reach,26-f),
                 (32+side*(reach+3),25-f),(32+side*(reach-3),31)],ICE)
            stroke([(32+side*(reach-4),35),(32+side*reach,39+f)],GOLD,2)
        bead(32,32,(5,4,3,2)[f],CREAM)
    elif sprite == 'player_counter':
        # Two illuminated quillons frame the opening counterstroke.
        for base in (32,212):
            a = base+f*10
            p = [polar(9,a-35),polar(19,a-24),polar(22,a-7),
                 polar(15,a),polar(12,a+44)]
            rim(p,GOLD)
            stroke(p[:3],CREAM,2)
        stroke([polar(15,225),polar(7,225)],JADE,2)
        stroke([polar(6+3*f,45),polar(12+4*f,45)],ICE,3)
    elif sprite == 'player_cast':
        # Six cut-paper petals contract after the first flash.
        span = (15,26,20,12)[f]
        for i in range(6):
            a = i*60-90
            rim([polar(6,a-20),polar(span,a-4),polar(span-3,a+9),
                 polar(8,a+21)],GOLD if i%2==0 else OX)
            stroke([polar(9,a-7),polar(span-4,a-5)],CREAM,2)
    elif sprite == 'player_loose':
        # A paired cord-shaped accent springs outward from the release.
        for side in (-1,1):
            x = 32+side*(8+f*3)
            points = [(x+side*6,11),(x,24-f),(x-side*3,32),
                      (x,40+f),(x+side*6,53)]
            stroke(points,INK,5)
            stroke(points,ICE,2)
            stroke([points[1],points[2]],CREAM,3)
        bead(26-3*f,23+3*f,3,GOLD)
    elif sprite == 'player_focus':
        # A pair of stained glass leaves unfolds around an open sight.
        for i in range(4):
            a = i*90+f*11
            p = [polar(11,a-15),polar(17,a-34),polar(25,a-15),
                 polar(22,a+5),polar(15,a+12)]
            rim(p,JADE if i%2==0 else OX)
            stroke(p[1:3],CREAM if i%2==0 else GOLD,2)
    elif sprite == 'player_catch':
        # Separated mint crescents gather around the interception aperture.
        radius = 25-3*f
        for a in (5,125,245):
            p = [polar(radius,a+i*9) for i in range(7)]
            p += [polar(radius-4,a+i*9) for i in reversed(range(7))]
            rim(p,JADE)
            stroke(p[:5],ICE,2)
            bead(*polar(radius-1,a+62),2,GOLD)
    elif sprite == 'player_rearm':
        # A small rotating three-tooth escapement shows recovery at the socket.
        for i in range(3):
            a = 120*i-90+f*18
            p = [polar(10,a-30),polar(14,a-24),polar(19,a-25),
                 polar(18,a),polar(12,a+14),polar(9,a+22)]
            rim(p,GOLD)
            stroke(p[1:4],CREAM,2)
        pen.ellipse((27,27,37,37),outline=OX,width=2)
    elif sprite == 'player_shot':
        # An illuminated bodkin with two folded chapel-arch vanes. The central
        # gold stem and the feathered tail separate it from a captured spear.
        length=(18,20,22,20)[f]
        for side in (-1,1):
            outer=[(32+side*3,27),(32+side*(19+f),17),(32+side*16,31),
                   (32+side*12,29),(32+side*9,37),(32+side*3,40)]
            rim(outer,GOLD)
            stroke([outer[1],(32+side*11,26),outer[-2]],CREAM,2)
        rim([(32,32-length),(37,28),(34,37),(32,50),(30,37),(27,28)],CREAM)
        stroke([(32,25),(32,41)],OX,2)
        for side in (-1,1):
            stroke([(32+side*3,39),(32+side*8,46+f)],GOLD,2)
    elif sprite == 'player_mark_direction':
        # A split shaft flanks the target; the tall arrowhead reads at lane distance.
        shift = (0,1,3,1)[f]
        for side in (-1,1):
            y = 32+side*10
            p = [(8+shift,y), (19+shift,y-side*2), (35+shift,y),
                 (34+shift,y+side*3), (17+shift,y+side*3)]
            rim(p,GOLD)
            stroke(p[:3],CREAM,2)
        tip = 52+shift
        rim([(38+shift,15),(tip,32),(38+shift,49),(40+shift,38),
             (46+shift,32),(40+shift,26)],JADE)
        stroke([(39+shift,17),(tip-1,32),(39+shift,47)],ICE,3)
        bead(13+f,32,2,GOLD)
    elif sprite == 'player_mark_inward':
        # Three foreshortened doorframes recede into the central opening.
        for tier,r in enumerate((24-f,18-f,11-f)):
            color = (JADE,GOLD,ICE)[tier]
            for sx,sy in ((-1,-1),(1,-1),(-1,1),(1,1)):
                x,y = 32+sx*r,32+sy*r
                length = 5 if tier<2 else 3
                p = [(x-sx*length,y),(x,y),(x,y-sy*length)]
                stroke(p,INK,5)
                stroke(p,color,2)
            for sx in (-1,1):
                if tier<2:
                    stroke([(32+sx*r,32+r),(32+sx*(r-5),32+r-5)],color,2)
    elif sprite == 'foil':
        a = -90+f*30
        p = [polar(r,a+t) for r,t in ((18,0),(6,75),(8,155),(4,248))]
        rim(p,GOLD)
        stroke(p[:2],CREAM,2)
    else:
        raise KeyError(sprite)
    return cell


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
            burst.append({'sprite':'foil','count':count,'diameterM':.036,'lifeS':.18,
                          'speedMps':.42,'gravityMps2':1.5,'spreadDeg':65,'emissionGain':.35})
        presets[name] = {'sprite':name,'diameterM':size,'lifeS':life,'orientation':orientation,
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
        pen.text((14,8),'VESPER OSSUARY   /   TRACKED WEAPON EFFECTS',font=font,fill=CREAM)
        pen.text((14,24),'Half-speed playback. All cues share the same scale.',font=font,fill=LILAC)
        for i,(name,recipe) in enumerate(data['presets'].items()):
            cx = (i%cols)*cell_w
            cy = header+(i//cols)*cell_h
            ox,oy = cx+cell_w//2,cy+72
            pen.rectangle((cx+3,cy+2,cx+cell_w-3,cy+cell_h-2),fill='#28262c')
            pen.text((cx+10,cy+10),labels[i],font=font,fill=CREAM)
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
        pen.line((x,y,x+.2*draw_scale,y),fill=CREAM,width=2)
        pen.text((x,y+8),'0.20 m',font=font,fill=CREAM)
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
