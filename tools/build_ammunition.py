"""Five pinch-held cartridge designs and two static ward fixtures with the standard ward atlas.

Six wax-tipped cartridges sit in a slotted walnut casket. Each waist pocket has
a hollow leather body and a belt loop. The game hangs five along the belt.
Both are viewed from 0.3–0.8 m. Caps: 420 and 650 triangles respectively.
"""
import sys
from pathlib import Path
from math import cos, sin, tau
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))
from library.kit import Kit
from library.bake import export

ROSTER={'munition-casket':'Ward cartridge casket','bullet-pouch':'Cartridge purse'}

# The pinch origin is halfway along the painted case; its nose points along
# Blender +Y (glTF -Z). The silhouettes stay distinct under monochrome light.
ROUND_TIPS = {
    'plain': ('brass', 'd9b378'), 'heavy': ('steel', 'aab8cd'),
    'cinder': ('wax', 'ff672e'), 'bile': ('glass', '99cb49'),
    'aether': ('glass', 'ae80ed'),
}
for kind in ROUND_TIPS:
    ROSTER['round-'+kind] = kind.title()+' ward round'


def cartridge(kind):
    k = Kit()
    def band(start, end, lower, upper, material, sides=10):
        k.limb((0,start,0), (0,end,0), lower, upper, material, sides)
    band(-.017,-.014,.009,.009,'brass')
    band(-.014,.007,.007,.008,'iron' if kind=='heavy' else 'brass')
    band(.005,.008,.0085,.0085,'steel')
    first = len(k.verts)
    material, colour = ROUND_TIPS[kind]
    if kind=='plain':
        k.ell((0,.011,0),(.0075,.009,.0075),material,10,4)
    elif kind=='heavy':
        band(.008,.014,.009,.010,material,8)
        band(.014,.018,.010,.007,material,8)
    elif kind=='cinder':
        for x,z in ((-.004,-.001),(.004,-.001),(0,.004)):
            k.limb((x,.008,z),(x,.021,z),.004,0,material,5)
    elif kind=='bile':
        k.ell((0,.015,0),(.009,.011,.009),material,8,4)
        band(.022,.025,.004,.003,material,8)
    else:
        band(.008,.014,.005,.010,material,4)
        band(.014,.028,.010,0,material,4)
    tint = tuple(int(colour[i:i+2],16)/255 for i in (0,2,4))
    for vertex in range(first,len(k.verts)):
        k.vertex_tints[vertex] = tint
    return k


def build(key):
    if key.startswith('round-'):
        return cartridge(key[6:])
    k=Kit()
    if key=='munition-casket':
        k.box((0,0,.022),(.120,.070,.044),'wood')
        for x in (-.053,.053):
            k.box((x,0,.024),(.010,.072,.048),'brass')
        k.box((0,.027,.058),(.120,.009,.038),'leather')
        for x in (-.017,.017):
            k.box((x,0,.048),(.003,.049,.008),'leather')
        for x in (-.038,.038):
            k.limb((x-.009,.025,.044),(x+.009,.025,.044),.004,.004,'brass',8)
        k.box((0,-.036,.030),(.018,.004,.022),'iron')
        k.box((0,-.039,.033),(.012,.003,.006),'brass')
        for x in (-.034,0,.034):
            for y in (-.015,.011):
                k.limb((x,y,.044),(x,y,.061),.009,.009,'brass',6)
                k.limb((x,y,.061),(x,y,.072),.009,.003,'wax',6)
    else:
        # Blender +Y is the outward face. Keep the rolled lip at hand height
        # and turn the leather down into the pocket to form a hollow lining.
        def ring(width, depth, height, center_y=0):
            return [(width*cos(tau*i/12), center_y+depth*sin(tau*i/12), height)
                    for i in range(12)]

        courses=[
            (ring(.025,.013,-.043), 'leather'),
            (ring(.033,.020,-.030,.002), 'leather'),
            (ring(.035,.023,.005,.001), 'leather'),
            (ring(.032,.019,.024), 'leather'),
            (ring(.034,.021,.027), 'leather'),
            (ring(.034,.021,.030), 'brass'),
            (ring(.030,.017,.030), 'leather'),
            (ring(.029,.016,.024), 'leather'),
            (ring(.024,.011,-.027), 'cloth'),
        ]
        bottom=courses[0][0]
        k.add(bottom,[tuple(reversed(range(12)))],'leather')
        for (lower,_),(upper,material) in zip(courses,courses[1:]):
            sides=[(i,(i+1)%12,12+(i+1)%12,12+i) for i in range(12)]
            k.add(lower+upper,sides,material)
        k.add(courses[-1][0],[tuple(range(12))],'cloth')

        # The arched strap encloses a through-slot for the belt on the rear.
        k.box((0,-.023,.020),(.024,.020,.008),'leather')
        k.box((0,-.031,-.001),(.024,.005,.049),'leather')
        k.box((0,-.022,-.022),(.024,.019,.008),'leather')
        for side in (-1,1):
            for z in (-.019,-.010,0,.010):
                k.limb((side*.020,.018,z),(side*.022,.017,z+.005),
                       .0013,.0013,'parchment',4)
        for x in (-.007,.007):
            k.limb((x,-.032,.017),(x,-.035,.017),.003,.0028,'brass',6)
    return k

caps={'munition-casket':420,'bullet-pouch':650}
caps.update({'round-'+kind:320 for kind in ROUND_TIPS})
targets=sys.argv[sys.argv.index('--')+1:] if '--' in sys.argv else caps
for key in targets:
    cap=caps[key]
    export(sys.modules[__name__],key,ROOT/'player'/(key+'.glb'),cap)
