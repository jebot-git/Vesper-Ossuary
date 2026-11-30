"""Six processional polearms, built upright then seated in the tracked grip frame."""
from math import cos, radians, sin

# Shape, pitch, second hand, rear cap, collar, leading point, shaft material.
# A wrist-relative position defines the surface swept for game contacts.
DESIGNS = {
    'requiem_crook': ('Requiem Crook', 'scythe', 55, .33, -.43, .87, (-.47,.91), 'wood'),
    'mourning_oar': ('Mourning Oar', 'scythe', 49, .32, -.50, .93, (.39,.69), 'wood'),
    'merchant_scales': ("Merchant’s Scales", 'scythe', 52, .30, -.38, .81, (-.37,.67), 'iron'),
    'tithe_chisel': ('Tithe Chisel', 'halberd', 58, .29, -.40, .76, (-.22,.88), 'wood'),
    'bone_ladder': ('Bone Ladder', 'halberd', 51, .35, -.48, .91, (.24,1.01), 'bone'),
    'sunken_abbot': ('Sunken Abbot', 'halberd', 47, .36, -.52, .96, (-.29,.95), 'wood'),
}

def profile(slug, original):
    title, family, pitch, hand, _, collar, tip, _ = DESIGNS[slug]
    angle = radians(pitch)
    def posed(x,z):
        return [x,round(z*cos(angle),6),round(-z*sin(angle),6)]
    return {
        **original, 'family':family, 'gripStyle':'spaced two-hand haft',
        'reference':original['reference']+'; '+title+' processional polearm',
        'supportGrip':posed(0,hand),
        'guardSegment':[posed(.019,hand+.11),posed(.019,collar-.05)],
        'strikeFace':{'center':posed(*tip),'normal':[1 if tip[0]>0 else -1,0,0],'radius':.066},
        'glyphMount':posed(.026,hand+.13),
    }

def blade(b, stations, metal, spine):
    """Faceted edge and stepped ridge on a single connected double-faced mesh."""
    vertices=[]
    for x1,z1,x2,z2 in stations:
        ridge_x=x1*.68+x2*.32
        ridge_z=z1*.68+z2*.32
        vertices.extend([(x1,-.012,z1),(ridge_x,-.027,ridge_z),(x2,-.002,z2),
                         (x2,.002,z2),(ridge_x,.027,ridge_z),(x1,.012,z1)])
    faces=[(5,4,3,2,1,0)]
    materials=[spine]
    for station in range(len(stations)-1):
        base=station*6
        for side in range(6):
            following=(side+1)%6
            faces.append((base+side,base+following,base+following+6,base+side+6))
            materials.append(spine if side in (0,4,5) else metal)
    last=len(vertices)-6
    faces.append(tuple(range(last,last+6)))
    materials.append(metal)
    # Consistent outward winding for blades which sweep in opposite directions.
    volume6=0.
    for f in faces:
        a=vertices[f[0]]
        for j in range(1,len(f)-1):
            c,d=vertices[f[j]],vertices[f[j+1]]
            volume6 += (a[0]*(c[1]*d[2]-c[2]*d[1])+a[1]*(c[2]*d[0]-c[0]*d[2])
                        +a[2]*(c[0]*d[1]-c[1]*d[0]))
    if volume6<0:
        faces=[tuple(reversed(f)) for f in faces]
    first=len(b.kit.materials)
    b.kit.add(vertices,faces,metal)
    b.kit.materials[first:]=materials

def build(b, slug):
    _, family, _, hand, heel, collar, _, shaft = DESIGNS[slug]
    b.grip(collar,heel,shaft,.021)
    b.wrap((0,0,hand-.067),(0,0,hand+.067),.023,'hide')
    b.rod((0,0,collar-.027),(0,0,collar+.057),.034,'brass',.030,8)
    b.rod((0,0,heel-.045),(0,0,heel+.026),.014,'iron',.031,8)
    # The blade and hand fitting remain on Grip. Only the suspended fitting moves.
    if slug=='requiem_crook':
        blade(b,[(.021,.90,-.013,.85),(-.06,1.04,-.104,.942),(-.185,1.12,-.203,1.029),
                 (-.302,1.098,-.314,1.027),(-.417,.991,-.389,.989),(-.47,.91,-.464,.913)],'steel','bone')
        b.rail([(0,.82),(-.102,.947),(-.255,1.047)],.012,'brass')
    elif slug=='mourning_oar':
        blade(b,[(-.035,.947,.017,.887),(.105,1.06,.116,.974),(.258,1.053,.214,.962),
               (.376,.954,.298,.925),(.415,.809,.376,.812),(.39,.69,.385,.699)],'steel','wood')
        b.rail([(0,.88),(.132,.963),(.236,.997)],.014,'iron')
    elif slug=='merchant_scales':
        blade(b,[(.015,.855,-.02,.786),(-.12,.914,-.12,.838),(-.26,.881,-.241,.811),
                 (-.34,.776,-.305,.769),(-.37,.67,-.362,.677)],'steel','brass')
        b.rail([(0,.811),(.115,.891),(.181,.872)],.016,'brass')
    elif slug=='tithe_chisel':
        blade(b,[(.011,.765,-.057,.747),(-.053,.917,-.167,.751),(-.109,.983,-.22,.88),
                 (-.125,1.008,-.173,.981)],'steel','iron')
        b.rail([(0,.804),(.091,.853),(.135,.824)],.013,'iron',tip=.003)
    elif slug=='bone_ladder':
        blade(b,[(-.008,.923,.041,.862),(.052,1.041,.151,.883),(.124,1.126,.24,1.01),
                 (.137,1.155,.175,1.129)],'bone','steel')
        for x in (-.065,-.018):
            b.rail([(0,.84),(x,.92),(x-.024,1.065)],.014,'bone')
        for z in (.94,1.002):
            b.rail([(-.077,z),(-.022,z)],.011,'brass')
    else:
        blade(b,[(.016,.963,-.052,.909),(-.066,1.10,-.159,.914),(-.158,1.15,-.29,.95),
                 (-.189,1.175,-.23,1.145)],'steel','brass')
        b.rail([(0,.94),(.124,.976),(.192,1.059)],.022,'iron',tip=.003)
        b.rail([(.002,1.03),(.139,1.003)],.013,'brass')
    if family=='halberd':
        b.ray(0,collar+.022,0,.306,.039,'steel')
        b.rail([(0,collar+.01),(0,collar+.218)],.011,'brass',-.016,.002)
    # Gilt seal on the shaft and a hanging red pennon at the head.
    b.rod((0,0,hand+.108),(0,0,hand+.155),.028,'brass',sides=8)
    sign=-1 if DESIGNS[slug][6][0]>0 else 1
    anchor=(sign*.024,-.012,collar+.015)
    b.moving('ProcessionPennon',anchor,turn=(12,sign*9,-7))
    x,y,z=anchor
    b.plate([(x,z),(x+sign*.049,z-.017),(x+sign*.080,z-.147),
             (x+sign*.045,z-.115),(x+sign*.033,z-.164)],'velvet',y-.012,.011)
    b.gem(x,z,.014,'brass',y-.022)
    b.fixed()
