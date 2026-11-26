"""Bestiary of the fever wards. All measurements are metres, with the face at -Y."""
from math import cos, pi, sin

from .kit import Kit


ROSTER = {}
DESCRIPTIONS = {}
_BUILDERS = {}


def species(name, role):
    def register(fn):
        ROSTER[fn.__name__] = name
        DESCRIPTIONS[fn.__name__] = role
        _BUILDERS[fn.__name__] = fn
        return fn
    return register


def build(slug):
    model = Kit()
    model.part("body", (0, 0, 0))
    _BUILDERS[slug](model)
    # Floor contact belongs to the grid. Fliers retain their authored clearance.
    if slug not in HOVER:
        floor = min(z for _, _, z in model.verts)
        model.verts = [(x, y, z-floor) for x, y, z in model.verts]
        model.parts = {name: ((x, y, z-floor) if parent else (0, 0, 0), parent)
                       for name, ((x, y, z), parent) in model.parts.items()}
    model.motion.update(TELEGRAPHS[slug])
    return model


SIDES = ((-1, "L"), (1, "R"))


def reflect(point, sign):
    x, y, z = point
    return (x * sign, y, z)


def tendon(k, points, radii, mat, sides=7):
    for index in range(len(points)-1):
        k.limb(points[index], points[index+1], radii[index], radii[index+1], mat, sides)


def eyes(k, x, y, z, radius, mat="glass"):
    for side, _ in SIDES:
        k.ell((side*x, y, z), (radius, radius*.65, radius), mat, 8, 4)


def horns(k, points, radii, mat="bone"):
    for side, _ in SIDES:
        tendon(k, [reflect(p, side) for p in points], radii, mat)


def skull(k, pivot, radii, mat="bone"):
    k.part("head", pivot, "body")
    k.ell(pivot, radii, mat, 10, 6)


def legs(k, hip, knee, heel, paw, girth, mat="hide", name="hind", hoof=False):
    """Digitigrade limb pair with distinct hock, wrist and toe silhouettes."""
    for side, suffix in SIDES:
        pts = [reflect(p, side) for p in (hip, knee, heel, paw)]
        k.part(f"{name}.{suffix}", pts[0], "body")
        tendon(k, pts, [girth, girth*.67, girth*.36, girth*.37], mat)
        x, y, z = pts[-1]
        r = girth*(.68 if hoof else .8)
        k.ell((x,y-.035,z), (r, 1.38*r, z), "iron" if hoof else mat, 7, 3)
        if not hoof:
            for dx in (-.36,.36):
                k.limb((x+dx*r,y-.6*r,z),(x+dx*r,y-1.6*r,z*.35),
                       r*.21,.004,"bone",5)


def buglegs(k, stalks, mat="scale"):
    """Legs rise to their lateral knee before descending to a narrow contact."""
    for i,(hip,knee,foot,radius) in enumerate(stalks):
        for side,suffix in SIDES:
            a,b,c = [reflect(pt, side) for pt in (hip,knee,foot)]
            k.part(f"leg{i+1}.{suffix}", a, "body")
            tendon(k,[a,b,c],[radius,radius*.67,.009],mat)
            k.ell(b,(radius*.87,)*3,"iron",6,3)


def feathers(k, side, tips, root, mat):
    for i, (x,z) in enumerate(tips):
        rx,ry,rz = root
        k.plate([(side*rx,rz),(side*(x-.075),z+.09),(side*x,z),
                 (side*(rx+.13),rz+.055)],ry+i*.026,.035,mat)


def wing(k, side, name, anchor, border, mat, spars=()):
    k.part(name+"."+("L" if side<0 else "R"),reflect(anchor,side),"body")
    k.plate([(side*x,z) for x,z in border],anchor[1],.045,mat)
    for x,z in spars:
        k.limb(reflect(anchor,side),(side*x,anchor[1]-.027,z),.035,.009,"bone",6)


def bulb(k,pivot,length,radius,mat="glass"):
    x,y,z = pivot
    k.limb(pivot,(x,y,z-length*.28),radius*.24,radius*.24,"brass",6)
    k.ell((x,y,z-length*.55),(radius,radius,length*.34),mat,8,4)
    k.limb((x,y,z-length*.73),(x,y,z-length),radius*.53,.006,"brass",6)


@species("Bridle Hound", "Runs down a straight corridor. A bolted muzzle bar spans its low head and raised hackles.")
def bridle_hound(k):
    k.ell((0,-.12,.78),(.24,.54,.31),"hide",10,6)
    k.ell((0,.38,.68),(.21,.29,.25),"hide")
    for i in range(5):
        y=-.36+i*.15
        tendon(k,[(0,y,.99),(0,y+.05,1.19-i*.035),(0,y+.16,1.27-i*.04)],
               [.095,.046,.006],"bone")
    legs(k,(.16,-.34,.82),(.19,-.36,.50),(.18,-.40,.22),(.18,-.43,.065),.105,name="fore")
    legs(k,(.14,.40,.72),(.20,.28,.43),(.19,.55,.21),(.16,.45,.064),.13)
    skull(k,(0,-.66,.88),(.19,.28,.19),"hide")
    k.box((0,-.91,.84),(.28,.30,.14),"iron")
    k.box((0,-.94,.915),(.30,.05,.038),"brass")
    eyes(k,.13,-.82,.97,.045,"blood")
    horns(k,[(.12,-.60,.99),(.17,-.54,1.18)],[.07,.008],"hide")


@species("Processional Hart", "A tall sentinel whose split rack carries pendulous votive lamps.")
def processional_hart(k):
    k.ell((0,.02,.92),(.24,.48,.33),"hide",10,6)
    k.limb((0,-.28,1.02),(0,-.49,1.49),.18,.105,"hide")
    legs(k,(.16,-.27,.96),(.18,-.24,.55),(.16,-.29,.21),(.17,-.32,.048),.085,name="fore",hoof=True)
    legs(k,(.14,.34,.92),(.16,.21,.62),(.21,.44,.32),(.19,.37,.05),.11,hoof=True)
    skull(k,(0,-.54,1.51),(.145,.24,.14))
    eyes(k,.105,-.655,1.57,.038)
    for s,_ in SIDES:
        main=[(.09,-.5,1.6),(.30,-.46,1.82),(.52,-.39,1.97),(.59,-.33,2.21)]
        tendon(k,[reflect(p,s) for p in main],[.066,.05,.035,.004],"bone")
        for x,z in ((.30,1.82),(.47,1.945)):
            tendon(k,[reflect((x,-.44,z),s),reflect((x-.018,-.48,z+.22),s)],[.035,.005],"bone")
        bulb(k,reflect((.46,-.40,1.95),s),.24,.055)


@species("Pallbearer Sow", "A coffin-bearing boar draws its long ivory sweep-tusk diagonally above a shorter iron cheek guard.")
def pallbearer_sow(k):
    k.omen_root_dip = 0.0
    k.ell((0,.04,.61),(.42,.58,.37),"hide",12,6)
    k.box((0,.14,.96),(.53,.88,.27),"wood")
    for y in (-.18,.43):
        k.box((0,y,.97),(.55,.074,.30),"brass")
    for i in range(3):
        k.box((0,-.08+i*.18,1.105),(.37,.028,.016),"bone")
    legs(k,(.29,-.32,.60),(.31,-.31,.33),(.29,-.36,.16),(.31,-.39,.07),.13,name="fore",hoof=True)
    legs(k,(.29,.39,.56),(.32,.27,.35),(.32,.47,.18),(.32,.42,.07),.14,hoof=True)
    skull(k,(0,-.52,.60),(.30,.33,.25),"hide")
    k.ell((0,-.80,.51),(.19,.12,.09),"iron")
    eyes(k,.22,-.71,.69,.05,"glass")
    # The sow lost its short tusk. A coffin corner nailed to that cheek
    # catches incoming attacks while the opposite tusk draws a high arc.
    k.part("cheek_guard",(-.22,-.67,.62),"head")
    k.plate([(-.10,.59),(-.19,.77),(-.39,.81),(-.48,.69),(-.37,.44),
             (-.23,.48)],-.795,.105,"iron")
    tendon(k,[(-.12,-.812,.60),(-.21,-.812,.75),(-.39,-.812,.79)],
           [.021,.029,.017],"brass",6)
    k.limb((-.20,-.73,.49),(-.27,-.86,.55),.090,.053,"bone")
    k.part("sweep_tusk",(.14,-.74,.52),"head")
    tendon(k,[(.14,-.74,.52),(.28,-.89,.53),(.44,-.95,.62),
              (.53,-.95,.79),(.54,-.92,.90)],[.081,.075,.052,.032,.002],"bone",8)
    k.limb((.18,-.78,.52),(.24,-.84,.53),.087,.080,"brass",8)
    k.use("head")
    k.plate([(-.12,.81),(0,.88),(.12,.81),(.078,.73),(0,.68),(-.078,.73)],
            -.83,.046,"blood")
    k.plate([(-.025,.79),(0,.83),(.025,.79),(0,.737)],-.836,.015,"bone")


@species("Siphon Courser", "This narrow six-legged runner stops to flare a white radial sucker.")
def siphon_courser(k):
    k.ell((0,.08,.80),(.19,.64,.22),"blood",10,5)
    for name,y,r in (("fore",-.4,.09),("mid",.02,.07),("aft",.48,.09)):
        legs(k,(.13,y,.79),(.27,y-.11,.60),(.20,y+.12,.29),(.22,y-.15,.046),r,"hide",name)
    skull(k,(0,-.55,.85),(.145,.20,.13),"blood")
    k.limb((0,-.62,.85),(0,-.81,.87),.11,.21,"blood",12)
    for i in range(12):
        a=i*pi/6
        k.limb((.18*cos(a),-.82,.87+.18*sin(a)),(.13*cos(a),-.87,.87+.13*sin(a)),
               .034,.005,"bone",5)
    k.ell((0,-.827,.87),(.064,.022,.062),"iron")
    k.part("tail",(0,.51,.8),"body")
    tendon(k,[(0,.5,.8),(.07,.88,.87),(.18,1.04,1.03),(.24,1.01,1.19)],
           [.09,.06,.036,.007],"blood")


@species("Sacristy Terrapin", "A crouching siege beast with a stepped stone shell, a central chapel spire and slit windows.")
def sacristy_terrapin(k):
    k.ell((0,0,.45),(.50,.57,.32),"scale",10,5)
    k.ell((0,.04,.64),(.48,.54,.40),"stone",8,5)
    k.box((0,.03,.97),(.29,.34,.33),"stone")
    k.limb((0,.03,1.10),(0,.03,1.49),.24,.013,"iron",4)
    for s,_ in SIDES:
        k.box((s*.15,-.02,.98),(.014,.12,.13),"glass")
        for y in (-.26,.30):
            k.limb((s*.28,y,.80),(s*.30,y,1.01),.11,.017,"brass",5)
    legs(k,(.32,-.28,.42),(.49,-.33,.28),(.49,-.36,.15),(.50,-.40,.08),.15,"scale","fore")
    legs(k,(.32,.27,.44),(.48,.34,.28),(.49,.38,.16),(.50,.43,.08),.15,"scale")
    skull(k,(0,-.55,.45),(.19,.24,.14),"scale")
    eyes(k,.135,-.70,.50,.045)


@species("Grave Shingle", "An anteater armored in overlapping funeral plaques. Its long probing tongue precedes its feet.")
def grave_shingle(k):
    k.ell((0,.02,.49),(.27,.43,.25),"hide",10,5)
    for i in range(7):
        y=-.30+i*.135
        scale=1-abs(i-2)*.09
        k.plate([(-.33*scale,.52),(-.21*scale,.77),(0,.89-i*.017),
                 (.21*scale,.77),(.33*scale,.52),(0,.63)],y,.095,"scale")
    for name,y in (("fore",-.24),("aft",.34)):
        legs(k,(.17,y,.43),(.26,y+.03,.31),(.24,y-.02,.16),(.25,y-.06,.055),.10,"hide",name)
    skull(k,(0,-.43,.46),(.18,.20,.14))
    k.limb((0,-.50,.48),(0,-.88,.34),.13,.031,"bone")
    tendon(k,[(0,-.86,.34),(.04,-1.01,.30),(.085,-1.10,.33)],[.027,.018,.004],"blood")
    eyes(k,.12,-.54,.52,.033)
    k.part("tail",(0,.43,.48),"body")
    tendon(k,[(0,.40,.48),(.03,.68,.38),(.11,.88,.26),(.19,1.04,.22)],
           [.18,.15,.085,.009],"scale")


@species("Triptych Lynx", "Three arching tails frame a lacquered feline death mask. One tail bears a wax seal.")
def triptych_lynx(k):
    k.ell((0,.03,.60),(.20,.41,.23),"hide",9,5)
    for i in (-1,0,1):
        k.part("tail"+str(i+2),(i*.09,.34,.64),"body")
        tendon(k,[(i*.09,.34,.64),(i*.25,.53,.86),(i*.38,.51,1.14),
                  (i*.39,.42,1.33),(i*.31,.34,1.29)],[.06,.055,.045,.03,.014],"hide")
        k.ell((i*.31,.34,1.27),(.043,.035,.067),"wax" if i==0 else "brass")
    legs(k,(.13,-.23,.62),(.18,-.18,.37),(.16,-.25,.18),(.17,-.29,.047),.085,name="fore")
    legs(k,(.14,.26,.60),(.20,.15,.39),(.19,.34,.22),(.16,.24,.052),.11)
    skull(k,(0,-.38,.77),(.185,.16,.16),"bone")
    horns(k,[(.10,-.37,.84),(.18,-.35,1.04)],[.085,.006],"hide")
    eyes(k,.086,-.51,.79,.039,"blood")


@species("Candle Ewe", "A woolly votive beast with three short necks and three candles above the flock of faces.")
def candle_ewe(k):
    k.ell((0,.08,.58),(.34,.42,.29),"wax",10,5)
    for i in range(8):
        a=i*pi/4
        k.ell((.24*cos(a),.09+.30*sin(a),.70),(.14,.15,.17),"wax",7,4)
    for name,y in (("fore",-.20),("aft",.34)):
        legs(k,(.21,y,.53),(.21,y+.015,.30),(.22,y+.04,.15),(.20,y,.048),.077,"hide",name,True)
    for i in (-1,0,1):
        x=i*.24
        z=.82-abs(i)*.09
        k.part("head"+str(i+2),(x*.6,-.21,.68),"body")
        k.limb((x*.6,-.21,.64),(x,-.42,z),.11,.082,"hide")
        k.ell((x,-.44,z),(.105,.17,.12),"bone",8,4)
        k.limb((x,-.43,z+.09),(x,-.43,z+.25),.042,.037,"wax",7)
        k.ell((x,-.43,z+.27),(.024,.024,.055),"blood",6,3)
        for s,_ in SIDES:
            k.ell((x+s*.070,-.55,z+.02),(.025,.018,.025),"glass",6,3)


@species("Hearse Crab", "A shieldlike left pincer and narrow right picking claw mark this sideways passage guard.")
def hearse_crab(k):
    k.ell((0,.06,.45),(.46,.31,.19),"scale",12,5)
    for y in (-.10,.05,.20):
        k.box((0,y,.60),(.55-abs(y)*.3,.05,.038),"iron")
    buglegs(k,[((.31,y,.44),(.57+i*.015,y+.09,.40),(.72,y+.18,.015),.055)
               for i,y in enumerate((-.14,.04,.22))])
    for s,label in SIDES:
        pivot=(s*.29,-.12,.46)
        k.part("claw."+label,pivot,"body")
        tendon(k,[pivot,(s*.53,-.31,.51),(s*.56,-.47,.60)],[.075,.055,.065],"scale")
        r=.22 if s<0 else .11
        k.ell((s*.53,-.51,.61),(r,.14,r*.8),"iron")
        for j in (-1,1):
            tendon(k,[(s*.53+j*r*.54,-.54,.66),(s*.53+j*r*.80,-.66,.77),
                      (s*.53+j*r*.45,-.72,.88)],[r*.45,r*.30,.008],"bone")
    k.use("body")
    for s,_ in SIDES:
        k.limb((s*.13,-.20,.53),(s*.17,-.28,.73),.035,.024,"bone")
        k.ell((s*.17,-.28,.74),(.045,.04,.045),"glass")


@species("Clockglass Widow", "Eight striped arching legs hold a narrow waist and a pair of clockglass reservoirs.")
def clockglass_widow(k):
    k.ell((0,-.20,.57),(.18,.23,.15),"scale")
    k.limb((0,.11,.65),(0,.11,.91),.23,.075,"glass",10)
    k.limb((0,.11,.91),(0,.11,1.20),.075,.22,"blood",10)
    for z in (.66,1.21):
        k.limb((0,.11,z-.022),(0,.11,z+.022),.23,.23,"brass",10)
    for s,_ in SIDES:
        k.limb((s*.20,.11,.68),(s*.20,.11,1.21),.021,.021,"iron",5)
    buglegs(k,[((.11,-.24+i*.11,.57),(.45+i*.065,-.57+i*.31,.88-abs(i-1)*.08),
                (.60+i*.065,-.80+i*.40,.012),.045) for i in range(4)])
    skull(k,(0,-.38,.55),(.17,.11,.12),"iron")
    for i in range(5):
        k.ell(((i-2)*.052,-.476,.57+.028*(1-abs(i-2)/2)),(.025,.017,.026),"blood",6,3)
    horns(k,[(.09,-.42,.51),(.11,-.53,.45),(.07,-.54,.40)],[.045,.026,.005])


@species("Sexton Scorpion", "An articulated crook carries a hanging handbell above the armored pincers.")
def sexton_scorpion(k):
    k.ell((0,-.05,.31),(.24,.44,.16),"scale",10,5)
    for i in range(4):
        k.ell((0,.02+i*.12,.31),(.23-i*.02,.10,.17-i*.012),"iron",8,4)
    buglegs(k,[((.16,-.27+i*.17,.30),(.36,-.31+i*.17,.33),(.48,-.37+i*.23,.009),.039)
               for i in range(4)])
    for s,suffix in SIDES:
        k.part("claw."+suffix,(s*.20,-.27,.32),"body")
        tendon(k,[(s*.20,-.27,.32),(s*.37,-.41,.31),(s*.36,-.60,.40)],[.07,.053,.042],"scale")
        for j in (-1,1):
            tendon(k,[(s*.36,-.57,.40),(s*.36+j*.09,-.70,.42),(s*.36+j*.05,-.80,.43)],
                   [.048,.036,.006],"bone")
    k.part("tail",(0,.34,.36),"body")
    tendon(k,[(0,.34,.36),(0,.57,.49),(0,.67,.77),(0,.59,1.00),(0,.39,1.13),
              (0,.26,1.09)],[.12,.11,.095,.08,.045,.028],"scale",8)
    k.limb((0,.26,.91),(0,.26,1.08),.103,.048,"brass",9)
    k.ell((0,.26,.895),(.034,.034,.048),"bone")


@species("Incense Train", "A winding many-legged body bears a procession of perforated incense pots.")
def incense_train(k):
    for i in range(7):
        x=.16*sin(i*.68)
        y=-.61+i*.207
        part="head" if i==0 else f"car{i}"
        k.part(part,(x,y-.085,.25),"body")
        k.ell((x,y,.27),(.18,.18,.15),"scale",8,4)
        if i in (1,3,5):
            k.limb((x,y,.38),(x,y,.49),.10,.14,"brass",8)
            k.limb((x,y,.49),(x,y,.59),.14,.036,"iron",8)
            k.ell((x,y,.60),(.035,.035,.037),"brass",6,3)
        for s,_ in SIDES:
            tendon(k,[(x+s*.13,y,.26),(x+s*.28,y-.08,.25),(x+s*.34,y-.13,.015)],
                   [.043,.032,.006],"bone",5)
        if i==0:
            horns(k,[(.10,y-.08,.26),(.17,y-.25,.27),(.10,y-.32,.33)],[.047,.026,.005])
            eyes(k,.095,y-.13,.31,.032)


@species("Margin Mantis", "Folded forelimbs form two sweeping calligraphic hooks below an angular mask.")
def margin_mantis(k):
    k.ell((0,.16,.64),(.16,.38,.19),"scale")
    k.limb((0,-.03,.66),(0,-.29,1.09),.135,.075,"hide")
    buglegs(k,[((.10,.10,.62),(.37,.00,.53),(.44,-.18,.012),.047),
               ((.10,.37,.61),(.31,.54,.69),(.40,.72,.012),.055)])
    skull(k,(0,-.31,1.11),(.20,.115,.12),"bone")
    eyes(k,.16,-.37,1.14,.063)
    horns(k,[(.09,-.28,1.18),(.20,-.18,1.40),(.23,-.10,1.50)],[.019,.014,.003],"brass")
    for s,label in SIDES:
        k.part("scythe."+label,(s*.10,-.18,.91),"body")
        tendon(k,[(s*.10,-.18,.91),(s*.27,-.39,.72),(s*.30,-.51,1.12)],
               [.065,.046,.034],"scale")
        k.plate([(s*.29,1.13),(s*.37,1.14),(s*.39,.90),(s*.27,.67),(s*.32,.95)],
                -.51,.034,"steel")
        for i in range(3):
            k.limb((s*.34,-.51,.93+i*.04),(s*.30,-.52,.92+i*.04),.016,.005,"bone",5)


@species("Sluice Beetle", "An iron shovel horn parts the way for paired elytra and four bright valve wheels.")
def sluice_beetle(k):
    k.ell((0,.04,.32),(.34,.42,.21),"hide")
    for s,label in SIDES:
        k.part("case."+label,(s*.05,.03,.47),"body")
        k.ell((s*.147,.15,.44),(.164,.33,.19),"iron",9,5)
        for y in (.00,.25):
            k.limb((s*.14,y,.58),(s*.14,y,.65),.073,.064,"brass",8)
            k.box((s*.14,y,.66),(.14,.027,.026),"steel")
    buglegs(k,[((.21,y,.31),(.37,y-.035,.33),(.43,y-.10,.011),.043) for y in (-.25,.03,.25)])
    skull(k,(0,-.37,.38),(.255,.20,.16),"scale")
    tendon(k,[(0,-.45,.41),(0,-.62,.46),(0,-.72,.62)],[.11,.085,.047],"iron",8)
    k.plate([(-.20,.63),(-.24,.74),(0,.71),(.24,.74),(.20,.63),(0,.56)],-.72,.065,"steel")
    eyes(k,.19,-.48,.44,.044)


@species("Votive Flea", "A tall arched flea folds enormous rear spring legs beneath a tiny lamp-like head.")
def votive_flea(k):
    k.ell((0,.03,.67),(.12,.36,.34),"blood",10,5)
    k.ell((0,.10,.76),(.112,.25,.31),"scale")
    for i in range(5):
        y=-.10+i*.076
        k.limb((0,y,.92),(0,y+.085,1.11-abs(i-2)*.035),.047,.007,"bone")
    legs(k,(.06,.19,.72),(.27,.29,.85),(.31,-.15,.14),(.32,-.36,.037),.115,"scale","spring")
    buglegs(k,[((.07,-.16,.58),(.20,-.19,.44),(.16,-.32,.011),.032),
               ((.07,.00,.54),(.23,.04,.35),(.24,-.05,.011),.028)])
    skull(k,(0,-.28,.72),(.11,.145,.13),"brass")
    eyes(k,.081,-.376,.745,.049)
    k.limb((0,-.36,.69),(0,-.55,.46),.048,.005,"bone")


@species("Vault Louse", "Overlapping pointed vaults protect a low isopod with broad front palps.")
def vault_louse(k):
    k.ell((0,0,.27),(.34,.56,.18),"hide")
    for i in range(7):
        y=-.38+i*.14
        span=.35-.035*abs(i-3)
        k.plate([(-span,.24),(-span*.90,.40),(0,.54+.025*(3-abs(i-3))),
                 (span*.90,.40),(span,.24),(0,.34)],y,.115,"stone" if i%2==0 else "scale")
    buglegs(k,[((.19,-.34+i*.13,.25),(.32,-.34+i*.13,.18),(.37,-.38+i*.13,.011),.029)
               for i in range(6)])
    skull(k,(0,-.52,.24),(.24,.15,.105),"iron")
    eyes(k,.18,-.60,.27,.029)
    horns(k,[(.13,-.58,.24),(.27,-.66,.27),(.34,-.77,.26)],[.075,.055,.014],"bone")


@species("Window Moth", "Four stained-glass wings frame a candle abdomen. The hindwings end in narrow streamers.")
def window_moth(k):
    k.ell((0,0,1.00),(.095,.22,.16),"wax")
    k.ell((0,.16,.91),(.077,.12,.16),"blood")
    for s,_ in SIDES:
        wing(k,s,"forewing",(.055,-.045,1.02),
             [(.055,1.02),(.34,1.39),(.81,1.51),(.74,1.19),(.46,.99),(.16,.95)],"glass",
             [(.81,1.51),(.74,1.19),(.46,.99)])
        wing(k,s,"hindwing",(.055,.055,.99),
             [(.055,.99),(.53,1.12),(.66,.87),(.51,.68),(.48,.39),(.40,.68),(.19,.77)],"cloth",
             [(.66,.87),(.48,.39)])
        k.ell((s*.44,.025,.88),(.10,.024,.07),"brass",8,4)
        k.ell((s*.44,-.003,.88),(.046,.014,.051),"glass",7,4)
    skull(k,(0,-.20,1.10),(.10,.095,.10),"wax")
    horns(k,[(.05,-.21,1.16),(.12,-.24,1.32),(.20,-.22,1.36)],[.018,.024,.006],"bone")


@species("Peal Bat", "Paired bell ears and a dangling forked tongue identify this broad membrane-winged flier.")
def peal_bat(k):
    k.ell((0,.02,1.07),(.13,.12,.24),"hide")
    for s,_ in SIDES:
        wing(k,s,"wing",(.09,.0,1.12),
             [(.09,1.12),(.34,1.52),(.84,1.36),(.68,1.19),(.64,.94),
              (.46,1.08),(.31,.85),(.24,.99),(.10,.88)],"hide",[(.34,1.52),(.64,.94),(.31,.85)])
    skull(k,(0,-.11,1.29),(.15,.13,.15),"hide")
    for s,_ in SIDES:
        k.limb((s*.11,-.085,1.36),(s*.19,-.07,1.59),.056,.098,"brass",8)
        k.limb((s*.19,-.07,1.57),(s*.20,-.07,1.60),.071,.071,"iron",8)
    eyes(k,.078,-.214,1.30,.032,"blood")
    for s,_ in SIDES:
        tendon(k,[(0,-.21,1.23),(0,-.24,1.14),(s*.055,-.25,1.07)],
               [.025,.016,.004],"blood",5)


@species("Pall Crane", "A tall carrion bird probes through the arch with a beak longer than its folded wings.")
def pall_crane(k):
    k.ell((0,.07,1.00),(.22,.37,.24),"cloth",10,5)
    for s,label in SIDES:
        k.part("leg."+label,(s*.10,.01,.94),"body")
        tendon(k,[(s*.10,.01,.94),(s*.15,-.03,.61),(s*.16,.10,.37),(s*.17,-.01,.064)],
               [.06,.045,.031,.021],"bone")
        for j in (-1,0,1):
            k.limb((s*.17,-.01,.064),(s*.17+j*.072,-.17+abs(j)*.035,.014),
                   .022,.005,"brass",5)
        k.part("wing."+label,(s*.14,-.1,1.10),"body")
        for i in range(5):
            k.limb((s*.175,-.10+i*.03,1.10),(s*(.24-i*.012),.41+i*.038,.91-i*.038),
                   .073,.012,"iron",5)
    k.part("head",(0,-.13,1.12),"body")
    tendon(k,[(0,-.13,1.08),(0,-.29,1.35),(0,-.25,1.61),(0,-.31,1.72)],
           [.13,.096,.073,.066],"cloth")
    k.ell((0,-.34,1.72),(.12,.16,.12),"bone")
    k.limb((0,-.41,1.70),(0,-1.01,1.58),.092,.007,"brass",5)
    eyes(k,.084,-.43,1.75,.036,"glass")


@species("Chasuble Ray", "A wide manta drifts overhead with a mitred brow and three long trailing ribbons.")
def chasuble_ray(k):
    k.ell((0,-.01,1.20),(.28,.38,.12),"scale",10,5)
    for s,_ in SIDES:
        wing(k,s,"fin",(.14,0,1.19),
             [(.10,1.18),(.36,1.34),(.92,1.48),(.78,1.26),(.55,1.12),(.29,1.08)],"cloth",
             [(.90,1.46),(.55,1.12)])
    skull(k,(0,-.29,1.22),(.245,.16,.10),"bone")
    k.plate([(-.16,1.24),(0,1.52),(.16,1.24),(0,1.18)],-.30,.07,"brass")
    eyes(k,.16,-.39,1.25,.045,"blood")
    for i in (-1,0,1):
        k.part("ribbon"+str(i+2),(i*.10,.23,1.19),"body")
        tendon(k,[(i*.10,.22,1.18),(i*.18,.49,1.08),(i*.22,.69,.89),(i*.22,.83,.76)],
               [.053,.041,.025,.007],"cloth",5)


@species("Catafalque Kite", "A skeletal vulture holds its flight feathers apart like the slats of a black funeral fan.")
def catafalque_kite(k):
    k.ell((0,0,1.05),(.15,.23,.18),"cloth")
    for s,label in SIDES:
        k.part("wing."+label,(s*.10,0,1.12),"body")
        tendon(k,[(s*.10,0,1.12),(s*.40,-.015,1.39),(s*.65,.02,1.40)],
               [.10,.075,.035],"bone")
        feathers(k,s,[(.98,1.32),(.92,1.17),(.80,1.07),(.65,.98),(.49,.95)],(.29,.04,1.34),"iron")
        k.limb((s*.08,.05,.95),(s*.10,.085,.76),.034,.024,"brass")
        for j in (-1,1):
            tendon(k,[(s*.10,.085,.76),(s*.10+j*.045,.04,.72),(s*.10+j*.04,-.005,.75)],
                   [.022,.014,.004],"bone",5)
    skull(k,(0,-.24,1.19),(.12,.16,.14))
    tendon(k,[(0,-.34,1.20),(0,-.48,1.16),(0,-.49,1.08)],[.077,.040,.006],"iron",6)
    eyes(k,.084,-.34,1.23,.034,"blood")


@species("Obol Wasp", "Circular coins flank a wasp with a long ant abdomen held under a pair of high wings.")
def obol_wasp(k):
    k.ell((0,-.08,1.03),(.135,.18,.15),"brass")
    k.limb((0,.03,1.08),(0,.27,1.10),.058,.038,"iron")
    k.part("tail",(0,.24,1.10),"body")
    k.ell((0,.42,1.06),(.14,.24,.14),"scale")
    k.limb((0,.56,1.02),(0,.73,.86),.072,.005,"bone")
    for s,_ in SIDES:
        wing(k,s,"wing",(.08,-.01,1.10),
             [(.08,1.10),(.28,1.43),(.51,1.54),(.60,1.48),(.49,1.30),(.20,1.12)],"glass",
             [(.51,1.54),(.49,1.30)])
        k.limb((s*.14,.0,1.11),(s*.27,-.025,.94),.023,.020,"brass")
        k.ell((s*.28,-.025,.86),(.105,.031,.105),"brass",10,4)
        k.ell((s*.28,-.054,.86),(.063,.016,.063),"bone")
    skull(k,(0,-.25,1.07),(.14,.12,.14),"iron")
    eyes(k,.10,-.34,1.11,.060)
    horns(k,[(.08,-.29,1.16),(.11,-.34,1.30),(.18,-.36,1.32)],[.022,.016,.004],"brass")


@species("Lamp Medusa", "A hanging ward lamp spreads twin brass shutters, baring an oxblood pupil between two pale volley sconces.")
def lamp_medusa(k):
    k.ell((0,0,1.17),(.32,.30,.29),"glass",12,6)
    k.limb((0,0,1.02),(0,0,1.08),.30,.30,"brass",12)
    k.limb((0,0,1.40),(0,0,1.53),.10,.018,"brass",8)
    # Both leaves close over the target at eye height. Their laterally
    # spaced hinges clear a central return lane as the sconces lift.
    k.part("lens",(0,-.26,1.19),"body")
    k.ell((0,-.285,1.19),(.163,.103,.157),"bone",12,5)
    k.ell((0,-.381,1.19),(.093,.021,.100),"blood",10,4)
    k.ell((0,-.403,1.19),(.030,.009,.056),"wax",8,4)
    for side,label in SIDES:
        k.part("shutter."+label,(side*.18,-.395,1.19),"body")
        k.plate([(side*x,z) for x,z in [(-.002,1.10),(.075,1.034),(.152,1.065),
                (.182,1.13),(.182,1.25),(.152,1.31),(.056,1.346),(-.002,1.276)]],
                -.430 if side<0 else -.424,.028,"iron")
        k.limb((side*.040,-.435,1.287),(side*.151,-.435,1.244),.014,.010,"brass",5)
        k.part("emitter."+label,(side*.21,-.10,1.17),"body")
        tendon(k,[(side*.21,-.10,1.17),(side*.38,-.11,1.33),(side*.49,-.14,1.32)],
               [.045,.038,.059],"brass",7)
        k.limb((side*.49,-.13,1.32),(side*.49,-.277,1.32),.084,.115,"bone",8)
        k.limb((side*.49,-.278,1.32),(side*.49,-.283,1.32),.084,.084,"glass",8)
        k.torus((side*.49,-.286,1.32),.088,.012,"brass",8,4)
    for i in range(8):
        a=i*pi/4
        x,y=.23*cos(a),.22*sin(a)
        k.part(f"tentacle{i:02d}",(x,y,1.04),"body")
        low=.53-.12*(i%3)
        tendon(k,[(x,y,1.04),(x*1.14,y*1.14,.86),(x*1.45,y*1.40,.73),
                  (x*1.40,y*1.40,low)],[.046,.036,.028,.011],"scale",6)
        bulb(k,(x*1.4,y*1.4,low+.05),.14,.034,"wax")


@species("Lantern Garpike", "An airborne deep-water pike turns a pale lure above its open two-part jaw.")
def lantern_garpike(k):
    k.ell((0,0,1.02),(.205,.46,.23),"scale",10,6)
    k.part("tail",(0,.29,1.02),"body")
    tendon(k,[(0,.27,1.04),(.075,.51,1.02),(.15,.70,1.03)],[.14,.09,.043],"scale")
    for j in (-1,1):
        k.limb((.15,.62,1.02),(.18,.87,1.02+j*.22),.072,.012,"cloth",5)
    for s,_ in SIDES:
        wing(k,s,"fin",(.12,-.08,1.01),[(.10,1.02),(.38,1.18),(.32,.99),(.20,.94)],"bone")
    skull(k,(0,-.35,1.05),(.19,.23,.14),"scale")
    for z,pitch in ((1.12,.015),(.99,-.055)):
        k.limb((0,-.41,z),(0,-.79,z+pitch),.108,.018,"bone",6)
        for i in range(4):
            y=-.48-i*.063
            k.limb((.046,y,z),(.046,y-.016,z+(-.042 if z>1 else .048)),.016,.004,"bone",5)
    eyes(k,.15,-.48,1.12,.051)
    tendon(k,[(0,-.30,1.15),(0,-.36,1.40),(0,-.53,1.49),(0,-.65,1.42)],
           [.035,.027,.022,.014],"brass")
    bulb(k,(0,-.65,1.43),.16,.065,"wax")


@species("Reliquary Snail", "A slow key bearer drags an upright spiral shell behind two glass-tipped feelers.")
def reliquary_snail(k):
    k.ell((0,0,.17),(.28,.56,.17),"hide",10,5)
    k.part("shell",(0,.12,.39),"body")
    k.ell((0,.13,.72),(.42,.25,.44),"stone",12,7)
    for s in (-1,1):
        curve=[]
        for i in range(28):
            angle=.4+i*.39
            r=.037+i*.012
            curve.append((r*cos(angle),.13+s*.22*(1-.55*(i/27)**2),.72+r*sin(angle)))
        tendon(k,curve,[.024+.0005*i for i in range(len(curve))],"brass",5)
    skull(k,(0,-.43,.31),(.20,.24,.16),"hide")
    for s,_ in SIDES:
        tendon(k,[(s*.11,-.47,.37),(s*.20,-.58,.56),(s*.22,-.62,.65)],
               [.047,.030,.018],"hide")
        k.ell((s*.22,-.62,.66),(.054,.05,.06),"glass")


@species("Hem Threader", "A loop of leech rises from the floor, its mouth ring held out like an infirmary needle eye.")
def hem_threader(k):
    points=[(-.28,.34,.10),(-.36,.18,.17),(-.28,.02,.29),(-.14,.02,.50),
            (-.06,.08,.72),(.06,.16,.87),(.24,.19,.85),(.34,.13,.70),
            (.34,-.01,.54),(.25,-.19,.46),(.14,-.38,.48)]
    radii=[.10,.12,.135,.14,.14,.13,.125,.12,.115,.10,.10]
    for i in range(len(points)-1):
        k.part(f"segment{i:02d}",points[i],"body" if i==0 else f"segment{i-1:02d}")
        k.limb(points[i],points[i+1],radii[i],radii[i+1],"blood" if i%2 else "hide",9)
        k.ell(points[i],(radii[i],)*3,"hide",8,4)
    k.part("head",points[-1],"segment09")
    k.limb(points[-1],(.14,-.49,.50),.11,.16,"blood",12)
    for i in range(10):
        a=i*pi/5
        k.limb((.14+.132*cos(a),-.49,.50+.132*sin(a)),
               (.14+.085*cos(a),-.53,.50+.085*sin(a)),.032,.004,"bone",5)


@species("Ambulance Star", "A five-armed ossuary star walks beneath a raised central blister, presenting a different arm on each step.")
def ambulance_star(k):
    k.ell((0,0,.34),(.22,.20,.14),"bone",10,5)
    k.ell((0,-.025,.49),(.095,.075,.13),"blood")
    for i in range(5):
        a=-pi/2+i*2*pi/5
        def radial(distance,z,turn=0):
            return (distance*cos(a+turn),distance*sin(a+turn),z)
        k.part(f"ray{i+1}",radial(.14,.33),"body")
        tendon(k,[radial(.09,.33),radial(.35,.36),radial(.54,.23,.08),radial(.64,.035,.17)],
               [.13,.10,.061,.021],"bone",8)
        for d,z,r in ((.27,.42,.053),(.39,.38,.041),(.49,.31,.03)):
            k.ell(radial(d,z), (r,r,r*.65),"glass",7,3)


@species("Rosary Asp", "A crowned serpent rises out of a bead-studded coil to open two striped hood panels.")
def rosary_asp(k):
    coil=[]
    for i in range(19):
        a=i*.46
        r=.36-i*.010
        coil.append((r*cos(a),.08+r*sin(a),.09+i*.006))
    tendon(k,coil,[.073+i*.002 for i in range(len(coil))],"scale",8)
    for p in coil[::3]:
        k.ell((p[0],p[1],p[2]+.065),(.062,.056,.051),"brass")
    k.part("neck",coil[-1],"body")
    tendon(k,[coil[-1],(-.12,-.03,.48),(.03,.01,.72),(0,-.03,.97)],
           [.11,.10,.082,.069],"scale",8)
    for s,_ in SIDES:
        k.plate([(s*.045,.95),(s*.28,.84),(s*.29,.69),(s*.12,.54),(s*.058,.58)],
                -.018,.072,"cloth")
        k.limb((s*.10,-.060,.68),(s*.23,-.06,.81),.020,.016,"bone",5)
    k.part("head",(0,-.04,.94),"neck")
    k.ell((0,-.13,.99),(.145,.20,.10),"bone",9,5)
    eyes(k,.101,-.246,1.025,.035,"blood")
    for i in (-1,0,1):
        k.limb((i*.07,-.12,1.06),(i*.09,-.115,1.20-abs(i)*.038),.036,.004,"brass",5)


@species("Font Hydra", "An overturned font sprouts three eel necks with toothed mouths at different heights.")
def font_hydra(k):
    k.limb((0,0,.018),(0,0,.22),.35,.23,"stone",9)
    k.limb((0,0,.18),(0,0,.53),.21,.38,"stone",9)
    k.limb((0,0,.49),(0,0,.57),.39,.39,"brass",9)
    k.ell((0,0,.54),(.33,.33,.10),"blood",9,4)
    for i in (-1,0,1):
        x=i*.145
        h=1.18+.21*(i==0)-.12*(i==1)
        base=(x,-.02,.55)
        k.part("neck"+str(i+2),base,"body")
        tendon(k,[base,(x*1.8,.03,.75),(x*2.35,.08,h-.15),(x*2.24,-.06,h)],
               [.093,.085,.067,.057],"scale",8)
        k.ell((x*2.24,-.125,h),(.09,.13,.08),"bone",8,4)
        for s,_ in SIDES:
            k.ell((x*2.24+s*.060,-.206,h+.02),(.026,.02,.025),"glass",6,3)
            k.limb((x*2.24+s*.04,-.22,h-.02),(x*2.24+s*.038,-.23,h-.10),
                   .014,.004,"bone",5)


@species("Choir Clam", "Two fluted shell fans open around a pearl choir. A fleshy siphon holds the front valve off the floor.")
def choir_clam(k):
    k.ell((0,.02,.18),(.33,.32,.18),"blood",9,5)
    for j,y in enumerate((-.16,.17)):
        k.part("valve"+str(j+1),(0,y,.16),"body")
        h=.62+j*.32
        span=.39+j*.06
        border=[(0,.12),(-span,.36),(-span*.95,h*.76),(-span*.64,h*.95),(0,h),
                (span*.64,h*.95),(span*.95,h*.76),(span,.36)]
        k.plate(border,y,.07,"scale" if j==0 else "bone")
        for x,z in border[1:]:
            k.limb((0,y-.025,.16),(x*.97,y-.043,z*.975),.032,.017,"brass",5)
    k.use("body")
    for i in (-1,0,1):
        x=i*.13
        k.limb((x,-.04,.27),(x,-.04,.60),.043,.030,"blood")
        k.ell((x,-.04,.65-.025*abs(i)),(.077,.065,.095),"wax")
    tendon(k,[(0,-.10,.21),(.18,-.29,.14),(.22,-.43,.10),(.18,-.52,.14)],
           [.095,.07,.047,.021],"blood")


@species("Marrow Parasol", "A gilled umbrella stands on three asymmetric bone stilts, a blood-red lure beneath its rim.")
def marrow_parasol(k):
    for i in range(3):
        a=-pi/2+i*2*pi/3
        def legpos(r,h,offset=0):
            return (r*cos(a+offset),r*sin(a+offset),h)
        joint=legpos(.083,.89)
        k.part(f"stilt{i+1}",joint,"body")
        tendon(k,[joint,legpos(.23,.56,.10),legpos(.37,.29,-.05),legpos(.44,.012,.11)],
               [.08,.067,.037,.009],"bone")
        k.ell(legpos(.23,.56,.10),(.065,.065,.065),"brass",7,4)
    k.part("hood",(0,0,.84),"body")
    k.limb((0,0,.79),(0,0,1.06),.092,.145,"bone",9)
    k.limb((0,0,1.00),(0,0,1.10),.41,.45,"wax",12)
    k.limb((0,0,1.10),(0,0,1.31),.45,.105,"hide",12)
    k.ell((0,0,1.29),(.12,.12,.08),"wax")
    for i in range(12):
        a=i*pi/6
        k.limb((.10*cos(a),.10*sin(a),.97),(.39*cos(a),.39*sin(a),1.03),
               .015,.024,"bone",5)
    bulb(k,(0,-.27,1.02),.32,.073,"blood")


@species("Cistern Cantor", "A squat bullfrog inflates two oxblood cheek sacs below an iron grille.")
def cistern_cantor(k):
    k.ell((0,.06,.39),(.35,.40,.25),"scale",12,6)
    for s,_ in SIDES:
        k.ell((s*.30,.17,.35),(.18,.27,.16),"scale",8,5)
    legs(k,(.22,-.20,.38),(.38,-.20,.27),(.31,-.30,.13),(.37,-.39,.046),.077,"hide","fore")
    legs(k,(.25,.22,.39),(.42,.05,.25),(.37,.37,.15),(.45,.22,.052),.13,"scale")
    skull(k,(0,-.28,.47),(.31,.25,.19),"scale")
    for s,_ in SIDES:
        k.ell((s*.20,-.39,.61),(.11,.10,.092),"bone")
        k.ell((s*.20,-.47,.62),(.056,.035,.047),"glass")
        k.ell((s*.25,-.43,.38),(.18,.15,.16),"blood",9,5)
    k.box((0,-.50,.47),(.25,.048,.082),"iron")
    for i in (-2,-1,0,1,2):
        k.box((i*.043,-.531,.47),(.014,.012,.067),"brass")


HOVER = {"window_moth", "peal_bat", "chasuble_ray", "catafalque_kite",
         "obol_wasp", "lamp_medusa", "lantern_garpike"}

# Degrees about Blender's X, Y and Z axes from neutral to the anticipation pose.
# Paired asymmetric rotations preserve each creature's frontal recognition mark.
TELEGRAPHS = {
    "bridle_hound": {"head": (-21, 2, 4), "fore.L": (13, 0, 0), "fore.R": (13, 0, 0)},
    "processional_hart": {"head": (31, 0, -9), "fore.L": (-19, 0, 0)},
    "pallbearer_sow": {"head": (-17, -34, 13), "sweep_tusk": (-9, -9, 0),
                      "cheek_guard": (9, 14, 8), "body": (0, 0, 0),
                      "fore.L": (0, 0, 0), "fore.R": (0, 0, 0),
                      "hind.L": (0, 0, 0), "hind.R": (0, 0, 0)},
    "siphon_courser": {"head": (-12, 0, 20), "mid.L": (-21, 0, 0), "tail": (22, 0, 13)},
    "sacristy_terrapin": {"head": (15, 0, 9), "fore.L": (10, 0, 0), "fore.R": (10, 0, 0)},
    "grave_shingle": {"head": (18, 0, -17), "tail": (0, 12, 32)},
    "triptych_lynx": {"head": (-15, -8, 8), "tail1": (8, -15, 0),
                      "tail2": (-12, 0, 9), "tail3": (8, 15, 0)},
    "candle_ewe": {"head1": (-8, 8, -24), "head2": (19, 0, 0), "head3": (-8, -8, 24)},
    "hearse_crab": {"claw.L": (-13, 28, -17), "claw.R": (9, -16, 26)},
    "clockglass_widow": {"head": (-17, 0, 0), "leg1.L": (-12, 13, 0), "leg1.R": (-12, -13, 0)},
    "sexton_scorpion": {"tail": (31, 0, 3), "claw.L": (-11, 0, 17), "claw.R": (-11, 0, -17)},
    "incense_train": {"head": (-22, 0, -18), "car1": (-8, 0, -9), "car6": (9, 0, 14)},
    "margin_mantis": {"scythe.L": (-37, 6, -14), "scythe.R": (-37, -6, 14), "head": (-8, 0, 4)},
    "sluice_beetle": {"head": (-33, 0, 0), "case.L": (0, 18, 0), "case.R": (0, -18, 0)},
    "votive_flea": {"spring.L": (22, 5, 0), "spring.R": (22, -5, 0), "head": (8, 0, 0)},
    "vault_louse": {"head": (13, 0, 16), "leg1.L": (-18, 7, 0), "leg1.R": (-18, -7, 0)},
    "window_moth": {"forewing.L": (0, 32, 0), "forewing.R": (0, -32, 0),
                    "hindwing.L": (0, 17, -4), "hindwing.R": (0, -17, 4)},
    "peal_bat": {"wing.L": (7, -34, 0), "wing.R": (7, 34, 0), "head": (-17, 0, 0)},
    "pall_crane": {"head": (29, 0, -7), "leg.R": (-24, 0, 0)},
    "chasuble_ray": {"fin.L": (0, 26, -8), "fin.R": (0, -26, 8), "ribbon2": (-24, 0, 10)},
    "catafalque_kite": {"wing.L": (-8, -27, -14), "wing.R": (-8, 27, 14), "head": (14, 0, 5)},
    "obol_wasp": {"tail": (35, 0, 0), "wing.L": (0, -30, 0), "wing.R": (0, 30, 0)},
    "lamp_medusa": {
        **{f"tentacle{i:02d}": (14*cos(i*pi/4), 14*sin(i*pi/4), 10) for i in range(8)},
        "body": (0, 0, 0), "lens": (0, 0, 0),
        "shutter.L": (0, 0, -85), "shutter.R": (0, 0, 85),
        "emitter.L": (-8, 9, -9), "emitter.R": (-8, -9, 9),
    },
    "lantern_garpike": {"head": (8, 0, -24), "tail": (-11, 0, 38)},
    "reliquary_snail": {"head": (-19, 0, -8), "shell": (0, -6, 0)},
    "hem_threader": {"segment03": (3, -3, 4), "segment05": (-3, -6, 5), "head": (20, 0, 11)},
    "ambulance_star": {f"ray{i+1}": (13*sin(i*2*pi/5), -13*cos(i*2*pi/5), 9) for i in range(5)},
    "rosary_asp": {"neck": (-17, 5, -16), "head": (23, 0, 18)},
    "font_hydra": {"neck1": (-18, -19, -8), "neck2": (24, 0, 6), "neck3": (-15, 18, 11)},
    "choir_clam": {"valve1": (27, 0, 0), "valve2": (-22, 0, 3)},
    "marrow_parasol": {"hood": (10, 11, 6), "stilt1": (9, 0, 6), "stilt2": (0, -7, 0)},
    "cistern_cantor": {"head": (-23, 0, 0), "hind.L": (19, 0, 0), "hind.R": (19, 0, 0)},
}
