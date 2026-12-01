"""Four-beat stained-glass flipbooks for the native combat billboard batches."""
from math import cos, radians, sin

from PIL import Image, ImageDraw, ImageFilter

CELL = 64
INK, CLARET, MADDER = '#211d20', '#693f43', '#ab7269'
BRASS, BONE = '#a88b60', '#dfd3b8'
PEWTER, SILVER = '#585e5b', '#b1b4a7'
SMOKE, ASH = '#615b59', '#a99e95'


def polar(r, degrees):
    a = radians(degrees)
    return (round(32+r*cos(a)), round(32+r*sin(a)))


def frame(name, f):
    image = Image.new('RGBA', (CELL, CELL))
    pen = ImageDraw.Draw(image)
    beat = (0, 1, 3, 2)[f]

    def plate(points, fill, glint=None):
        pen.polygon(points, fill=fill, outline=INK, width=1)
        if glint:
            pen.line(points[:3], fill=glint, width=2)

    def facet(angle, inner, shoulder, outer, half_angle, fill, edge):
        pts = [polar(inner,angle),polar(shoulder,angle-half_angle),
               polar(outer,angle),polar(shoulder,angle+half_angle)]
        plate(pts,fill,edge)

    def band(start, sweep, outer, width, fill, edge):
        angles = [start+sweep*i/12 for i in range(13)]
        rim = [polar(outer,a) for a in angles]
        plate(rim+[polar(outer-width,a) for a in reversed(angles)],fill)
        pen.line(rim,fill=edge,width=2)

    def tracery(angle, origin, height, span, metal, edge):
        # A pointed chapel window. Splayed sill, upright jambs, and the
        # changing curvature of the arch remain distinct in a 64-pixel cell.
        u, v = cos(radians(angle)), sin(radians(angle))
        def pt(x, y):
            return (round(32+(origin+y)*u-x*v),round(32+(origin+y)*v+x*u))
        outer = [pt(span*x,height*y) for x,y in (
            (-.65,0),(-1,.08),(-.83,.17),(-.83,.43),(-.66,.67),
            (-.38,.83),(0,1),(.38,.83),(.66,.67),(.83,.43),
            (.83,.17),(1,.08),(.65,0))]
        pen.line(outer,fill=INK,width=5)
        pen.line(outer,fill=metal,width=3)
        pen.line(outer[2:7],fill=edge,width=2)
        for side in (-1,1):
            pen.line([pt(side*span*.78,height*.34),pt(side*span*.37,height*.42),
                      pt(0,height*.65)],fill=metal,width=1)

    def foil_leaf(angle, radius, span, fill):
        # Two round shoulders and a long point give each leaf its trefoil cusp.
        pts=[polar(radius-span,angle),polar(radius-span*.6,angle-14),
             polar(radius,angle-17),polar(radius+1,angle-8),polar(radius+4,angle),
             polar(radius+1,angle+8),polar(radius,angle+17),polar(radius-span*.6,angle+14)]
        plate(pts,fill,BONE)

    if name in ('bolt_catch','player_catch','player_focus'):
        # Four pointed openings form the catchable rose window. The smaller
        # catch cue closes into three lobes, distinct from the hostile thorns.
        count=3 if name=='player_catch' else 4
        reach=(15-f if name=='player_catch' else 14+beat)
        for i in range(count):
            a=i*360/count-90+(f*3 if name!='player_catch' else -f*5)
            tracery(a,8,reach,9,PEWTER,SILVER)
            foil_leaf(a+180/count,16+beat//2,5,BRASS if name!='player_focus' else CLARET)
        for i in range(count):
            a=i*360/count-90+(f*3 if name!='player_catch' else -f*5)
            band(a+12,360/count-24,10,2,PEWTER,SILVER)
    elif name=='bolt_hazard':
        for i in range(3):
            a = -90+i*120+f*13
            plate([polar(4,a-46),polar(15,a-41),polar(27,a),polar(17,a-4),
                   polar(12,a+46),polar(6,a+75)],CLARET,MADDER)
        plate([polar(12,a+f*13) for a in (-90,30,150)],MADDER,BONE)
        for i in range(3):
            a=-90+i*120+f*13
            plate([polar(14,a-30),polar(19,a-59),polar(13,a-43)],CLARET,MADDER)
        pen.ellipse((29,29,35,35),fill=INK,outline=MADDER)
    elif name in ('player_shot','bolt_return','player_point'):
        # Arrowhead runs up the card. A separate pair of fins carries the return.
        tip = 6+beat
        plate([(32,tip),(40,24),(35,35),(32,49),(28,35),(24,24)],
              BRASS if name=='player_shot' else PEWTER,BONE)
        pen.line([(32,tip+3),(32,36)],fill=BONE,width=3)
        wing = 17 if name=='bolt_return' else 13 if name=='player_point' else 9
        for side in (-1,1):
            pts=[(32+side*3,31),(32+side*8,28),(32+side*wing,20+beat),
                 (32+side*(wing-2),31),(32+side*6,37),(32+side*4,44)]
            plate(pts,PEWTER if name!='player_point' else CLARET,SILVER)
            pen.line([(32+side*2,39),(32+side*7,41),(32+side*8,38)],fill=BRASS,width=2)
        tracery(90,8,14-f,4,BRASS,SILVER)
    elif name in ('melee_arc','player_edge','player_counter'):
        start = -154+16*f
        width = 9 if name=='player_counter' else 7
        ink = CLARET if name=='melee_arc' else PEWTER
        band(start,135,25,width,ink,MADDER if name=='melee_arc' else SILVER)
        for i in (18,58,98):
            a=start+i
            # The blade's trailing edge peels into three hooked iron thorns.
            plate([polar(24,a),polar(24,a+19),polar(19,a+22),polar(12,a+35),
                   polar(14,a+25),polar(18,a+12)],BRASS,BONE)
        foil_leaf(start+139,22,5,ink)
        if name=='player_counter':
            band(start+188,82,18,5,CLARET,MADDER)
    elif name in ('tell_guard','player_parry','player_mark_direction'):
        # Main axis points up in velocity/guard-aligned billboard coordinates.
        if name=='player_mark_direction':
            # A parted reliquary lance, with hooked quillons framing the sight.
            tip=6+beat
            plate([(32,tip),(43,tip+14),(39,tip+14),(32,tip+8),(25,tip+14),
                   (21,tip+14)],BRASS,BONE)
            for side in (-1,1):
                x=32+side*12
                pen.line([(x+side*4,28),(x+side*7,27),(x+side*6,32),(x,36),
                          (x,46-f),(x-side*3,51-f)],fill=PEWTER,width=4)
                pen.line([(x,36),(x,45-f)],fill=SILVER,width=2)
        else:
            for side in (-1,1):
                x=32+side*(8+beat)
                metal=PEWTER if name=='player_parry' else CLARET
                plate([(x,7+beat),(x+side*8,19),(x+side*4,18),(x+side*3,23),
                       (x+side*4,43),(x,54-beat),(x-side*2,41),(x-side*2,21)],metal,
                      SILVER if name=='player_parry' else BRASS)
                pen.line([(x+side*2,17),(x+side*7,23),(x+side*8,28),
                          (x+side*6,31)],fill=BRASS,width=2)
            tracery(90,2,13+beat,5,BRASS,BONE)
    elif name in ('tell_dodge','tell_volley'):
        if name=='tell_dodge':
            for j in range(3):
                y=14+14*j+beat
                span=8+j*3
                # Three receding pointed vaults open in the direction of escape.
                path=[(32-span,y+6),(32-span,y+2),(32-span+2,y-2),
                      (32,y-8),(32+span-2,y-2),(32+span,y+2),(32+span,y+6)]
                pen.line(path,fill=INK,width=6)
                pen.line(path,fill=BRASS if j<2 else PEWTER,width=4)
                pen.line(path[:4],fill=BONE,width=2)
        else:
            for j in (-1,0,1):
                x=32+14*j
                tip=7+abs(j)*7+beat
                pts=[(x-5,46),(x-5,tip+12),(x-3,tip+5),(x,tip),(x+4,tip+6),
                     (x+5,tip+12),(x+5,46)]
                pen.line(pts,fill=CLARET,width=5)
                pen.line(pts[:4],fill=BONE,width=2)
                pen.line([(x,tip+9),(x,41)],fill=BRASS,width=2)
                pen.line([(x-5,46),(x+5,46)],fill=BRASS,width=3)
    elif name in ('weapon_release','player_cast','player_loose'):
        count = {'weapon_release':6,'player_cast':4,'player_loose':2}[name]
        for i in range(count):
            a = i*360/count-90 + (25 if name=='player_loose' else 0)
            r=(20,26,22,17)[f]
            # A muzzle flare shaped like taper flames from a ring of candles.
            plate([polar(8+f,a-12),polar(r-3,a-13),polar(r,a+beat*3),
                   polar(r-5,a+3),polar(15+beat,a+16),polar(9+f,a+12)],
                  BRASS if i%2==0 else CLARET,BONE)
            band(a+12,34,11+beat,3,PEWTER,SILVER)
    elif name in ('stagger_break','weakpoint_hit','intercept_spark','player_blunt'):
        count = {'stagger_break':5,'weakpoint_hit':4,'intercept_spark':7,'player_blunt':3}[name]
        for i in range(count):
            a=i*360/count-90
            r=16+3*f
            facet(a,3+3*f,r-4,r+1,19,CLARET if name in ('stagger_break','player_blunt') else PEWTER,BONE)
            band(a+6,360/count-23,r,4,BRASS if name=='stagger_break' else PEWTER,
                 MADDER if name=='stagger_break' else SILVER)
    elif name in ('counter_open','player_mark_inward','player_rearm'):
        count=3 if name=='player_rearm' else 4
        for i in range(count):
            a=i*360/count+(45 if name=='player_mark_inward' else -90)
            if name=='player_rearm': a+=f*12
            r=17+beat
            band(a-25,50,r+3,5,CLARET if name=='counter_open' else PEWTER,BRASS if name=='counter_open' else SILVER)
            tracery(a,r-6,10,4,BRASS,BONE)
    elif name in ('dodge_wake','tackle_dust'):
        if name=='dodge_wake':
            for j in range(3):
                x=9+14*j+beat
                plate([(x,49),(x+3,28),(x+12,12+j*2),(x+9,31),(x+6,44)],PEWTER,SILVER)
        else:
            for i in range(5):
                x=9+i*11
                y=41-abs(i-2)*3-beat
                plate([(x-4,y+7),(x-4,y-3),(x+1,y-13-f),(x+5,y-4),(x+3,y+5)],SMOKE,ASH)
    elif name in ('chip','cinder','foil'):
        a=-90+f*18
        if name=='cinder':
            plate([polar(8,a+160),polar(8,a-50),polar(19,a-16),
                   polar(13,a+5),polar(9,a+38)],CLARET,BRASS)
        else:
            plate([polar(9,a+154),polar(6,a-68),polar(18,a-5),
                   polar(9,a+31),polar(3,a+76)],PEWTER,SILVER)
            pen.line([polar(7,a+158),polar(13,a)],fill=BRASS,width=1)
    else:
        raise ValueError(name)

    # Soft emissive fringe stays inside the cell gutter. Hollow centre marks
    # remain clear, even over black dungeon walls.
    halo = image.getchannel('A').filter(ImageFilter.GaussianBlur(1.15)).point(lambda a: int(a*.33) if a>35 else 0)
    halo.paste(0,(0,0,64,4));halo.paste(0,(0,60,64,64))
    halo.paste(0,(0,0,4,64));halo.paste(0,(60,0,64,64))
    fringe=Image.new('RGBA',image.size,SILVER if name.startswith('player') or name=='bolt_catch' else BRASS)
    fringe.putalpha(halo)
    return Image.alpha_composite(fringe,image)


def emission(image):
    # Light the enamel moderately and the bright enamel edges strongly.
    return Image.frombytes('L',image.size,bytes(
        min(230,max(0,(max(r,g,b)-84)*3//2)) if alpha else 0
        for r,g,b,alpha in image.getdata()))
