"""Traversable ward architecture and encounter dressing. Tile size is two metres."""
from math import cos, pi, sin

from .kit import Kit

ROSTER={'ward_flagstones':'Flagstone square','ossuary_corner':'Blind corner','crossing_vault':'Crossing vault',
        'ward_partition':'Blind ward wall','gate_of_receipts':'Gate of receipts','descending_steps':'Crypt stair',
        'dispensary_chest':'Dispensary chest','debtor_plate':'Debtor’s pressure plate','tithe_altar':'Tithe altar',
        'patient_cot':'Patient cot','bone_drawers':'Ossuary drawers','ink_basin':'Notary’s ink basin',
        'suture_spool':'Suture spool','mourning_coin':'Mourning coin','incense_cone':'Vigil incense',
        'sharpening_stone':'Sharpening stone','armour_patchwork':'Armour patchwork',
        'wax_pass':'Sealed ward pass','salt_purse':'Purse of grey salt','pilgrim_lantern':'Pilgrim lantern'}
PICKUPS={'sharpening_stone','armour_patchwork','suture_spool','mourning_coin','incense_cone','wax_pass','salt_purse','pilgrim_lantern'}

def floor(k):
    for row in range(4):
        edges=(-1,-.5,0,.5,1) if row%2==0 else (-1,-.75,-.25,.25,.75,1)
        for lo,hi in zip(edges,edges[1:]):
            k.box(((lo+hi)/2,-.75+.5*row,-.042),(hi-lo-.003,.496,.084),'stone')

def column(k,x,y):
    k.box((x,y,.09),(.28,.28,.18),'stone')
    k.limb((x,y,.17),(x,y,1.81),.115,.096,'stone',8)
    k.box((x,y,1.85),(.27,.27,.13),'ceramic')

def build(id):
    k=Kit()
    if id in ('ward_flagstones','ossuary_corner','crossing_vault'):
        floor(k)
        if id=='ossuary_corner':
            k.box((.94,0,.98),(.12,2,1.96),'stone')
            k.box((0,.94,.98),(2,.12,1.96),'stone')
            column(k,.84,.84)
        if id=='crossing_vault':
            for x in (-.87,.87):
                for y in (-.87,.87):
                    column(k,x,y)
                    k.limb((x,y,1.9),(x*.53,y*.53,2.55),.105,.105,'stone')
                    k.limb((x*.53,y*.53,2.55),(0,0,2.83),.105,.09,'ceramic')
            k.ell((0,0,2.79),(.17,.17,.13),'brass')
    elif id=='ward_partition':
        k.box((0,0,1),(2,.18,2),'stone')
        for p in (-.84,0,.84): column(k,p,-.10)
        k.box((0,-.095,1.55),(2,.035,.08),'brass')
    elif id=='gate_of_receipts':
        for x in (-.87,.87): column(k,x,0)
        for i in range(-4,5):
            x=i*.16
            k.limb((x,0,.22),(x,0,1.98),.019,.019,'iron',5)
            k.limb((x,0,.22),(x,0,.11),.044,0,'brass',4)
        for z in (.49,1.38,1.96): k.box((0,0,z),(1.63,.08,.065),'iron')
    elif id=='descending_steps':
        for i in range(8):
            height=(8-i)*.125
            k.box((0,-.875+i*.25,height/2),(2,.25,height),'stone')
    elif id=='dispensary_chest':
        k.box((0,0,.245),(.77,.41,.43),'wood')
        k.box((0,0,.50),(.81,.45,.10),'wood')
        for x in (-.27,.27): k.box((x,0,.28),(.049,.46,.56),'iron')
        k.box((0,-.23,.44),(.108,.022,.14),'brass')
        k.torus((0,-.259,.37),.046,.009,'brass')
    elif id=='debtor_plate':
        k.box((0,0,.028),(.83,.83,.056),'stone')
        k.limb((0,0,.056),(0,0,.081),.35,.31,'brass',8)
        k.box((0,0,.084),(.22,.043,.01),'iron')
    elif id=='tithe_altar':
        for x in (-.51,.51): k.box((x,0,.38),(.20,.45,.76),'stone')
        k.box((0,0,.79),(1.48,.64,.12),'ceramic')
        k.box((.18,-.29,.66),(.29,.065,.39),'velvet')
        k.limb((-.33,.06,.85),(-.33,.06,1.02),.035,.12,'brass',9)
    elif id=='patient_cot':
        for x in (-.35,.35):
            for y in (-.73,.73): k.limb((x,y,0),(x,y,.55),.027,.027,'iron')
        k.box((0,0,.41),(.76,1.59,.095),'wood')
        k.box((0,-.18,.49),(.78,1.12,.085),'cloth')
        k.ell((0,.52,.49),(.30,.19,.096),'leather')
    elif id=='bone_drawers':
        k.box((0,0,.74),(1.20,.44,1.48),'wood')
        for x in (-.29,.29):
            for z in (.23,.57,.91,1.25):
                k.box((x,-.235,z),(.53,.052,.29),'iron')
                k.box((x,-.27,z),(.17,.026,.062),'parchment')
    elif id=='ink_basin':
        k.limb((0,0,0),(0,0,.12),.25,.17,'stone',8)
        k.limb((0,0,.12),(0,0,.67),.12,.10,'ceramic',8)
        k.limb((0,0,.67),(0,0,.85),.12,.31,'stone',10)
        k.limb((0,0,.85),(0,0,.854),.284,.284,'glass',10)
    elif id=='sharpening_stone':
        # Palm-sized coffin-shaped honing slate, brass ferrule and leather lash.
        k.plate([(-.071,.010),(-.051,.003),(.067,.003),(.077,.017),
                 (.060,.031),(-.050,.031)],-.022,.044,'stone')
        k.box((-.040,0,.017),(.013,.049,.035),'leather')
        k.box((-.051,0,.017),(.004,.047,.033),'brass')
        # Leather thumb loop is anchored through the ferrule.
        k.torus((-.066,0,.036),.018,.0024,'leather')
        for i in range(3):
            k.limb((-.022+.018*i,-.014,.031),(-.014+.018*i,.011,.031),
                   .0011,.00045,'ceramic',4)
        # A shallow metal maker's inset and honing strokes make the small
        # repair tool readable without changing its palm grip or length.
        k.box((.039,0,.032),(.023,.025,.002),'iron')
        for y in (-.011,.011):
            k.limb((.029,y,.034),(.049,y,.034),.001,.001,'brass',4)
    elif id=='armour_patchwork':
        # Staggered fabric edges and an X of waxed cord distinguish the repair bundle.
        k.box((0,0,.007),(.105,.074,.014),'leather')
        k.box((-.007,.004,.018),(.094,.079,.009),'cloth')
        k.box((.002,-.003,.025),(.089,.070,.006),'hide')
        for side in (-1,1):
            k.limb((-.041,-side*.028,.030),(.041,side*.028,.030),.003,.003,'wax',5)
        k.limb((-.022,-.039,.033),(.038,.033,.033),.0025,.0006,'steel',5)
        for side in (-1,1):
            for i in range(5):
                x=-.032+i*.015
                k.limb((x,side*.029,.028),(x+.007,side*.032,.028),
                       .0013,.0013,'parchment',4)
        # A small folded tab gives the layered bundle a readable pull edge.
        k.box((.033,.027,.030),(.020,.012,.006),'leather')
        k.box((.033,.027,.034),(.008,.006,.002),'brass')
    elif id=='suture_spool':
        for z in (.008,.081): k.limb((0,0,z),(0,0,z+.011),.044,.044,'bone',10)
        k.limb((0,0,.019),(0,0,.081),.035,.035,'cloth',10)
        # A continuous waxed-linen strand follows the faceted core. Connect
        # successive rings so highlights flow around every turn of the spool.
        rings=[]
        for step in range(65):
            a=step*pi/8
            z=.023+.053*step/64
            rings.extend(((.036+.0028*cos(b))*cos(a),(.036+.0028*cos(b))*sin(a),
                          z+.0028*sin(b)) for b in (0,pi/2,pi,3*pi/2))
        sides=[(4*i+j,4*(i+1)+j,4*(i+1)+(j+1)%4,4*i+(j+1)%4)
               for i in range(64) for j in range(4)]
        k.add(rings,sides,'leather')
        # The curved surgical needle clips into the lower flange.
        points=[(-.027,-.023,.011),(-.043,-.016,.030),(-.046,-.012,.052),
                (-.039,-.013,.069),(-.029,-.021,.077)]
        for i,(a,b) in enumerate(zip(points,points[1:])):
            k.limb(a,b,.0021,.0003 if i==3 else .0021,'steel',5)
        for z in (.018,.082):
            k.limb((0,0,z),(0,0,z+.002),.035,.035,'brass',10)
    elif id=='mourning_coin':
        k.limb((0,.005,.049),(0,-.005,.049),.049,.049,'brass',12)
        k.plate([(-.022,.054),(0,.078),(.021,.054),(0,.028)],-.007,.003,'iron')
    elif id=='incense_cone':
        k.limb((0,0,0),(0,0,.017),.044,.047,'brass',8)
        k.limb((0,0,.017),(0,0,.125),.033,.002,'wax',8)
        k.limb((0,0,.015),(0,0,.020),.045,.043,'iron',10)
        for i in range(3):
            z=.039+i*.023
            radius=.033-(z-.017)*.031/.108
            k.limb((0,0,z),(0,0,z+.003),radius+.001,radius,'cloth',8)
        k.limb((0,0,.117),(0,0,.126),.005,.001,'blood',6)
        for x in (-.021,.021):
            k.limb((x,-.032,.020),(x*.72,-.024,.043),.0015,.001,'brass',4)
    elif id=='wax_pass':
        k.box((0,0,.082),(.105,.013,.164),'parchment')
        k.box((0,-.008,.06),(.107,.004,.016),'cloth')
        k.limb((0,-.008,.058),(0,-.017,.058),.022,.019,'blood',7)
    elif id=='salt_purse':
        k.ell((0,0,.059),(.063,.045,.060),'leather')
        k.limb((0,0,.095),(0,0,.134),.031,.042,'hide',7)
        k.limb((0,0,.108),(0,0,.115),.033,.033,'cloth',7)
        for side in (-1,1):
            k.limb((side*.020,-.025,.113),(side*.039,-.036,.084),
                   .003,.002,'velvet',5)
            k.ell((side*.039,-.036,.082),(.004,.004,.006),'brass')
        for x,y,r in ((-.017,0,.009),(.004,-.009,.011),(.019,.005,.008)):
            k.limb((x,y,.130),(x+.002,y,.140),r,r*.35,'bone',5)
        # Reinforced stitched base follows the rounded pouch without affecting
        # the dose interaction point at its opening.
        for x in (-.026,0,.026):
            k.limb((x,-.039,.033),(x+.009,-.040,.037),.0015,.0015,'cloth',4)
    elif id=='pilgrim_lantern':
        from .tripo_fittings import add_fitting
        # A separate burner collar seats the hexagonal chimney on the neck
        # of the copper tank. The hanging ring retains its original mount.
        add_fitting(k,'lantern-reservoir',(0,0,.035),(.140,.134,.070),
                    'reservoir_copper',triangle_limit=430)
        k.limb((0,0,.066),(0,0,.077),.028,.061,'brass',6)
        k.limb((0,0,.077),(0,0,.082),.061,.061,'iron',6)
        k.limb((0,0,.082),(0,0,.153),.057,.052,'glass',6)
        for i in range(6):
            a=i*pi/3
            k.limb((.058*cos(a),.058*sin(a),.080),(.054*cos(a),.054*sin(a),.155),
                   .0038,.0032,'brass',5)
        k.limb((0,0,.153),(0,0,.192),.068,.023,'iron',6)
        k.torus((0,0,.212),.025,.004,'brass')
        k.limb((.049,0,.077),(.067,0,.077),.004,.004,'steel',6)
        k.limb((.064,0,.077),(.070,0,.077),.012,.012,'brass',10)
        for x in (-.025,.025):
            k.limb((x,-.023,.168),(x*.72,-.022,.179),.007,.004,'reservoir_copper',6)
        # A shoulder tab on the tank makes its control side identifiable while
        # preserving the .212 m hanging ring and the incense-cup mount.
        k.box((.048,-.048,.045),(.018,.010,.018),'brass')
    else: raise KeyError(id)
    return k
