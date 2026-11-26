"""The inhabitants of the drowned infirmary.

Dimensions are metres. Front is -Y. Profiles determine the supporting anatomy;
each named enemy then receives an authored face, implement and garment or shell.
Motion pivots remain in world rest space for the shared rigid-joint baker.
"""
from dataclasses import dataclass
from math import cos, pi, sin

from .kit import Kit


@dataclass(frozen=True)
class Anatomy:
    hip: float
    chest: float
    span: float
    girth: float
    lean: float
    reach: float
    stance: float
    legs: str
    flesh: str
    coat: str
    skull: str


# hip/shoulder height, half shoulder width, thickness, forward slouch, forelimb
# reach, stance, supporting anatomy, skin, outer garment and head surface.
PROFILES = {
    'ink_surgeon': Anatomy(.88,1.46,.24,.14,.09,.62,.19,'stride','bone','hide','wax'),
    'flue_keeper': Anatomy(.84,1.39,.22,.13,.16,.70,.16,'stride','hide','cloth','iron'),
    'cistern_diver': Anatomy(.65,1.28,.33,.22,.04,.65,.25,'greaves','hide','iron','brass'),
    'marrow_notary': Anatomy(.91,1.49,.19,.13,.16,.55,.15,'cassock','bone','cloth','bone'),
    'carrion_chandler': Anatomy(.64,1.16,.30,.24,.13,.50,.22,'cassock','wax','wax','wax'),
    'mortuary_bellows': Anatomy(.72,1.36,.31,.22,.22,.66,.21,'stride','hide','hide','iron'),
    'glass_lecturer': Anatomy(1.09,1.64,.19,.13,.01,.69,.11,'stilts','glass','cloth','glass'),
    'vestry_porter': Anatomy(.69,1.23,.35,.20,.27,.59,.23,'stride','hide','hide','bone'),
    'shutter_saint': Anatomy(.84,1.43,.23,.16,.00,.65,.14,'cassock','wood','cloth','wood'),
    'tide_chorister': Anatomy(.89,1.48,.29,.19,.02,.58,.14,'train','scale','cloth','bone'),
    'choir_twin': Anatomy(.86,1.42,.31,.18,.07,.64,.18,'cassock','bone','cloth','hide'),
    'vesper_astronomer': Anatomy(.99,1.51,.19,.12,.02,.65,.12,'stilts','bone','cloth','steel'),
    'thorn_abbess': Anatomy(.83,1.51,.26,.16,.04,.64,.15,'train','wood','cloth','wood'),
    'salter_of_names': Anatomy(.58,1.12,.29,.20,.13,.55,.20,'cassock','stone','cloth','stone'),
    'organ_votary': Anatomy(.90,1.46,.27,.18,.11,.55,.19,'cassock','wax','cloth','wax'),
    'night_cartographer': Anatomy(.99,1.43,.19,.13,.23,.69,.25,'stride','bone','hide','bone'),
    'tithe_weight': Anatomy(.56,1.16,.35,.24,.03,.55,.30,'greaves','stone','iron','iron'),
    'latch_bailiff': Anatomy(.87,1.51,.30,.16,.02,.63,.20,'greaves','hide','iron','iron'),
    'wheel_penitent': Anatomy(.76,1.24,.24,.13,.19,.71,.17,'wheel','bone','hide','bone'),
    'urn_groom': Anatomy(.71,1.17,.29,.19,.10,.60,.19,'cassock','wax','cloth','glass'),
    'pulpit_runner': Anatomy(1.08,1.52,.19,.11,.16,.53,.23,'stilts','bone','wood','wood'),
    'wax_arbitrator': Anatomy(.70,1.34,.32,.18,.00,.56,.24,'cassock','wax','iron','wax'),
    'quay_knocker': Anatomy(.69,1.26,.34,.21,.20,.75,.22,'stride','hide','iron','iron'),
    'undertow_usher': Anatomy(.73,1.35,.25,.15,.00,.66,.13,'train','scale','cloth','glass'),
    'hearth_chimera': Anatomy(.59,1.21,.33,.22,.18,.71,.27,'greaves','iron','wood','iron'),
    'velum_dancer': Anatomy(.97,1.46,.18,.12,.03,.68,.28,'stride','wax','cloth','wax'),
    'cradle_widow': Anatomy(.80,1.30,.22,.16,.26,.77,.20,'train','hide','cloth','bone'),
    'knuckle_pilgrim': Anatomy(.55,1.15,.34,.22,.27,.98,.24,'stride','hide','hide','bone'),
    'mirrorgraft': Anatomy(.96,1.47,.27,.15,.02,.71,.18,'stilts','glass','steel','glass'),
    'scarlet_almoner': Anatomy(.75,1.36,.28,.18,.08,.55,.16,'cassock','blood','cloth','bone'),
    'ossuary_surrogate': Anatomy(.92,1.41,.19,.12,.01,.72,.20,'stilts','bone','bone','bone'),
    'last_archivist': Anatomy(.66,1.29,.31,.20,.21,.65,.23,'wheel','wood','cloth','wax'),
}


def translated(a, b):
    return tuple(x+y for x,y in zip(a,b))


class Socket:
    """Draw around a rest-space pivot while assigning geometry to its owning joint."""
    def __init__(self, kit, part, origin):
        self.k, self.part, self.origin = kit, part, origin

    def pt(self, p):
        return translated(self.origin,p)

    def ell(self, p, radii, mat, sides=8, rings=4):
        self.k.use(self.part)
        self.k.ell(self.pt(p),radii,mat,sides,rings)

    def rod(self, a,b,r1,r2,mat,sides=6):
        self.k.use(self.part)
        self.k.limb(self.pt(a),self.pt(b),r1,r2,mat,sides)

    def track(self, pts,r,mat,end=None):
        for i,(a,b) in enumerate(zip(pts,pts[1:])):
            self.rod(a,b,r,end if i==len(pts)-2 and end is not None else r,mat)

    def box(self, p,size,mat):
        self.k.use(self.part)
        self.k.box(self.pt(p),size,mat)

    def panel(self, xz,y,depth,mat):
        self.k.use(self.part)
        ox,oy,oz=self.origin
        self.k.plate([(ox+x,oz+z) for x,z in xz],oy+y,depth,mat)

    def hoop(self, p,rx,rz,r,mat,n=10):
        x,y,z=p
        pts=[(x+rx*cos(i*2*pi/n),y,z+rz*sin(i*2*pi/n)) for i in range(n)]
        self.track(pts+[pts[0]],r,mat)

    def studs(self, pts,r,mat):
        for p in pts:
            self.ell(p,(r,r,r),mat,6,3)


# Shoulder-relative elbow and hand offsets as fractions of arm reach. The sign
# mirrors the lane across the sternum. Silhouettes remain clear in the rest pose.
GESTURES = {
    'rest': ((.14,.04,-.48),(.19,-.22,-.99)),
    'present': ((.27,.01,-.45),(.06,-.52,-.32)),
    'high': ((.42,.00,-.17),(.40,-.23,.30)),
    'guard': ((.27,.01,-.37),(-.16,-.39,-.22)),
    'beckon': ((.44,-.13,-.24),(.65,-.34,-.13)),
    'clutch': ((.19,.06,-.45),(-.21,-.21,-.33)),
    'brace': ((.43,.11,-.33),(.35,-.16,-.80)),
    'drag': ((.16,.13,-.48),(.17,.28,-.94)),
    'crawl': ((.24,.12,-.47),(.10,-.31,-.957)),
}
STANCE = {
    'ink_surgeon': ('present','beckon'), 'flue_keeper': ('present','drag'),
    'cistern_diver': ('rest','guard'), 'marrow_notary': ('present','clutch'),
    'carrion_chandler': ('clutch','present'), 'mortuary_bellows': ('brace','present'),
    'glass_lecturer': ('high','present'), 'vestry_porter': ('clutch','drag'),
    'shutter_saint': ('guard','clutch'), 'tide_chorister': ('beckon','beckon'),
    'choir_twin': ('clutch','high'), 'vesper_astronomer': ('present','guard'),
    'thorn_abbess': ('rest','beckon'), 'salter_of_names': ('clutch','present'),
    'organ_votary': ('clutch','clutch'), 'night_cartographer': ('present','rest'),
    'tithe_weight': ('brace','rest'), 'latch_bailiff': ('high','guard'),
    'wheel_penitent': ('brace','drag'), 'urn_groom': ('present','clutch'),
    'pulpit_runner': ('high','brace'), 'wax_arbitrator': ('high','present'),
    'quay_knocker': ('guard','brace'), 'undertow_usher': ('present','beckon'),
    'hearth_chimera': ('rest','guard'), 'velum_dancer': ('high','beckon'),
    'cradle_widow': ('clutch','drag'), 'knuckle_pilgrim': ('crawl','crawl'),
    'mirrorgraft': ('present','beckon'), 'scarlet_almoner': ('present','drag'),
    'ossuary_surrogate': ('rest','brace'), 'last_archivist': ('clutch','present'),
}


class Figure:
    def __init__(self, asset_id):
        p=PROFILES[asset_id]
        self.gestures=STANCE[asset_id]
        k=self.k=Kit()
        self.p=p
        hip=(0,0,p.hip)
        chest=(0,-p.lean,p.chest)
        skull=(0,-p.lean-.055,p.chest+.215)
        self.ground=self.joint('Root',(0,0,0))
        self.hips=self.joint('Hips',hip,'Root')
        self.hips.ell((0,0,0),(p.span*.8,p.girth,.13),p.coat)
        self.body=self.joint('Chest',hip,'Hips',chest)
        b=self.body
        b.rod((0,p.lean,p.hip-p.chest),(0,0,-.10),p.span*.57,p.span*.88,p.coat,8)
        b.ell((0,0,-.1),(p.span,p.girth,.20),p.coat)
        b.rod((0,0,-.03),(0,-.04,.15),.075,.06,p.flesh)
        b.rod((0,p.lean*.7,p.hip-p.chest+.07),(0,p.lean*.6,p.hip-p.chest+.12),
              p.span*.66,p.span*.67,'hide',8)
        self.head=self.joint('Head',(0,skull[1],skull[2]-.1),'Chest',skull)
        self.head.ell((0,0,0),(.107,.108,.138),p.skull,8,4)
        self.head.ell((0,-.040,-.068),(.081,.078,.085),p.skull)
        self.head.rod((-.077,-.086,.024),(.077,-.086,.024),.026,.025,'iron',6)
        self.head.studs([(-.047,-.11,.029),(.047,-.11,.029)],.018,'glass')
        self.legs()
        self.left,self.right=self.arms()

    def joint(self,name,pivot,parent=None,origin=None):
        self.k.part(name,pivot,parent)
        return Socket(self.k,name,origin or pivot)

    def legs(self):
        p=self.p
        if p.legs=='wheel':
            self.hips.hoop((0,-.01,-p.hip/2+.036),p.hip*.45,p.hip*.5,.042,'iron',12)
            self.hips.hoop((0,.13,-p.hip/2+.036),p.hip*.45,p.hip*.5,.035,'wood',12)
            for i in range(8):
                a=i*pi/4
                self.hips.rod((0,-.01,-p.hip/2),(cos(a)*p.hip*.43,-.01,-p.hip/2+sin(a)*p.hip*.47),.027,.018,'wood')
            self.hips.rod((0,-.11,-p.hip/2),(0,.17,-p.hip/2),.078,.06,'brass')
            return
        if p.legs in ('train','cassock'):
            flare=p.span*(1.31 if p.legs=='train' else 1.1)
            self.hips.rod((0,.026,-.72*p.hip),(0,0,.025),flare,p.span*.68,p.coat,10)
            hem=-.79*p.hip
            for side in (-1,1):
                self.hips.panel([(side*.025,-.04),(side*p.span*.56,.03),
                                 (side*flare*.84,hem),(side*.095,hem+.05)],
                                -.118,.035,'hide' if p.legs=='train' else p.coat)
        for sign,side in [(-1,'R'),(1,'L')]:
            h=(sign*p.stance*.64,0,p.hip)
            knee=(sign*p.stance,-.08*sign-.07,p.hip*.51)
            ankle=(sign*p.stance,.075*sign,.10)
            thigh=self.joint('Thigh.'+side,h,'Hips')
            self.k.limb(h,knee,p.girth*.58,p.girth*.39,p.coat,7)
            shin=self.joint('Shin.'+side,knee,'Thigh.'+side,ankle)
            if p.legs=='stilts':
                self.k.limb(knee,ankle,.062,.023,'wood',6)
                shin.rod((0,0,-.08),(0,0,.105),.034,.047,'brass')
            else:
                self.k.limb(knee,ankle,p.girth*.48,.052,'iron' if p.legs=='greaves' else 'hide',7)
            shin.ell((0,-.055,-.042),(.071,.13,.058),'iron' if p.legs=='greaves' else 'hide')
            if p.legs=='greaves':
                thigh.ell((knee[0]-h[0],knee[1]-h[1]-.045,knee[2]-h[2]),
                          (.10,.10,.12),'iron')

    def arms(self):
        p=self.p
        hands=[]
        for sign,side in [(1,'L'),(-1,'R')]:
            shoulder=(sign*p.span,-p.lean,p.chest-.05)
            pose = GESTURES[self.gestures[len(hands)]]
            elbow,hand = [translated(shoulder,(sign*x*p.reach,y*p.reach,z*p.reach))
                          for x,y,z in pose]
            self.joint('Arm.'+side,shoulder,'Chest')
            self.k.limb(shoulder,elbow,p.girth*.60,.060,p.coat,7)
            self.k.ell(shoulder,(p.girth*.64,p.girth*.66,p.girth*.66),p.coat,7,4)
            socket=self.joint('Forearm.'+side,elbow,'Arm.'+side,hand)
            self.k.limb(elbow,hand,.058,.044,p.flesh,7)
            socket.ell((0,0,-.012),(.053,.064,.075),p.flesh,7,4)
            hands.append(socket)
        return hands


def beak(h,length,mat):
    h.rod((0,-.075,-.004),(0,-.105-length,-.10),.079,.008,mat,5)


def hood(h,mat='cloth'):
    h.ell((0,.055,.018),(.153,.119,.161),mat)
    for s in (-1,1):
        h.panel([(s*.062,.121),(s*.13,.10),(s*.152,-.190),(s*.095,-.141)],-.062,.047,mat)


def crown(h,points,width,height,mat):
    for i in range(points):
        a=2*pi*i/points
        x,y=width*cos(a),width*sin(a)
        h.rod((x,y,.09),(x*1.22,y*1.22,height),.028,.003,mat,5)


def apron(f,mat='hide'):
    w=f.p.span
    low=f.p.hip-f.p.chest-.19
    f.body.panel([(-w*.56,-.075),(w*.56,-.075),(w*.74,low+.05),
                  (w*.18,low),(-w*.69,low+.04)],-f.p.girth*.94,.038,mat)


def lamp(s,at,r=.10):
    x,y,z=at
    s.ell(at,(r*.72,r*.72,r*1.16),'glass',8,4)
    s.rod((x,y,z-r*1.13),(x,y,z-r*.94),r*.92,r,'brass',8)
    s.rod((x,y,z+r*.9),(x,y,z+r*1.30),r,r*.28,'brass',8)
    for dx,dy in [(-1,0),(1,0),(0,-1),(0,1)]:
        s.rod((x+dx*r*.8,y+dy*r*.8,z-r),(x+dx*r*.8,y+dy*r*.8,z+r),
              r*.1,r*.10,'brass',5)


def candles(s,points):
    for x,y,z,height in points:
        s.rod((x,y,z),(x,y,z+height),.027,.021,'wax',7)
        s.ell((x,y,z+height+.014),(.012,.012,.026),'brass',6,3)


def ink_surgeon(f):
    # Two oversized open scissor eyes frame the cutting arm.
    hood(f.head,'hide')
    beak(f.head,.12,'bone')
    apron(f,'wax')
    for side in (-1,1):
        f.right.hoop((side*.054,-.025,.055),.047,.067,.013,'brass',8)
        f.right.panel([(side*.063,.01),(0,-.095),(side*.174,-.40),
                       (side*.061,-.15)],-.043,.019,'steel')
    f.left.box((0,-.025,-.085),(.135,.07,.18),'wood')
    f.left.box((0,-.064,-.085),(.109,.014,.13),'glass')


def flue_keeper(f):
    f.head.rod((0,0,.085),(0,.025,.28),.19,.096,'iron',8)
    beak(f.head,.07,'iron')
    for side in (-1,1):
        f.body.rod((side*.115,.09,-.37),(side*.115,.15,.26),.065,.054,'brass')
        f.body.rod((side*.115,.15,.25),(side*.16,.21,.31),.055,.063,'iron')
    f.left.track([(0,0,-.22),(0,0,.65),(.06,0,.75),(.24,0,.75),(.26,0,.64)],.019,'iron')
    lamp(f.left,(.26,0,.53))


def cistern_diver(f):
    f.head.ell((0,0,.025),(.207,.181,.20),'brass',10,5)
    f.head.ell((0,-.169,.045),(.129,.038,.113),'glass')
    f.head.hoop((0,-.188,.047),.132,.115,.020,'iron',10)
    for s in (-1,1):
        f.head.rod((s*.049,-.205,-.049),(s*.049,-.205,.135),.009,.009,'brass',5)
        f.body.ell((s*.13,.13,-.19),(.085,.11,.30),'iron',8,4)
    f.left.track([(0,0,0),(.16,-.05,-.03),(.21,0,-.21),(.12,.095,-.28)],.032,'hide')
    f.right.rod((0,.05,-.105),(0,-.23,.18),.047,.027,'brass')


def marrow_notary(f):
    f.head.panel([(-.13,.12),(-.08,.25),(.045,.21),(.11,.28),(.15,.10)],
                 -.009,.10,'wax')
    f.body.box((-.16,.13,-.34),(.13,.16,.49),'wood')
    apron(f,'bone')
    f.left.panel([(-.05,-.21),(.062,-.19),(.052,.07),(.005,.33),(-.083,.10)],.01,.018,'bone')
    f.left.rod((0,.015,-.27),(0,.015,.18),.011,.019,'iron',5)
    f.right.box((0,-.055,.06),(.21,.09,.30),'hide')
    f.right.box((0,-.107,.06),(.035,.015,.25),'brass')


def carrion_chandler(f):
    f.head.ell((-.08,0,.016),(.147,.123,.165),'wax')
    candles(f.head,[(-.13,0,.12,.20),(.012,0,.11,.11),(.071,.055,.085,.21)])
    for s in (-1,1):
        f.body.ell((s*.29,0,-.07),(.12,.15,.12),'wax')
        candles(f.body,[(s*.30,0,.005,.14),(s*.22,.06,.018,.09)])
    lamp(f.right,(0,0,-.15),.128)
    for i in range(5):
        x=(i-2)*.07
        f.body.rod((x,-.174,-.10),(x+.02,-.172,-.26-.062*(i%2)),.039,.012,'wax')


def mortuary_bellows(f):
    f.head.box((0,-.092,-.025),(.176,.105,.115),'iron')
    for s in (-1,1):
        f.head.track([(s*.066,-.145,-.015),(s*.15,-.18,-.10),(s*.22,-.13,-.22)],.031,'hide')
    for i in range(6):
        f.body.ell((0,.145,-.47+i*.106),(.25-.014*abs(i-3),.21,.068),
                   'hide' if i%2 else 'brass',8,3)
    f.right.rod((0,0,-.04),(-.03,-.26,.12),.08,.06,'brass')
    f.right.rod((-.03,-.26,.12),(-.04,-.37,.16),.06,.10,'iron')


def glass_lecturer(f):
    f.head.hoop((0,0,.035),.198,.248,.018,'brass',12)
    for s in (-1,1):
        f.head.panel([(s*.05,.08),(s*.14,.015),(s*.21,.27)],.01,.035,'glass')
    f.body.panel([(-.16,0),(-.07,-.41),(0,-.51),(.073,-.41),(.16,0)],-.10,.025,'glass')
    f.right.track([(0,0,-.39),(0,0,.42),(-.07,0,.54),(0,0,.67),
                   (.07,0,.54),(0,0,.42)],.018,'brass')
    f.right.ell((0,0,.54),(.038,.045,.073),'glass')


def vestry_porter(f):
    hood(f.head)
    # Hinged reliquary nearly twice the carrier's torso size.
    f.body.panel([(-.29,-.54),(.29,-.54),(.35,.28),(0,.52),(-.35,.28)],.17,.25,'wood')
    for x in (-.224,.224):
        f.body.box((x,.18,-.07),(.040,.29,.75),'iron')
    f.body.box((0,.29,.175),(.64,.1,.052),'brass')
    f.body.box((0,.29,-.34),(.58,.10,.054),'brass')
    apron(f)
    f.right.hoop((-.02,-.02,-.09),.09,.113,.023,'iron')


def shutter_saint(f):
    # Folding screen triptych frames the wooden effigy.
    for s in (-1,1):
        f.body.panel([(s*.14,-.28),(s*.40,-.27),(s*.48,.34),(s*.31,.55),
                      (s*.16,.39)],.095,.049,'wood')
        f.body.track([(s*.17,0,-.24),(s*.21,0,.34),(s*.31,0,.46),
                      (s*.42,0,.32),(s*.38,0,-.23)],.019,'brass')
        for j in range(4):
            z=-.16+j*.11
            f.body.rod((s*.21,-.006,z),(s*.38,-.006,z+.044),.019,.013,'bone',5)
    f.head.panel([(-.14,-.11),(.14,-.11),(.125,.14),(0,.22),(-.125,.14)],-.085,.032,'wood')
    f.head.panel([(-.09,0),(.09,0),(0,.04)],-.115,.014,'glass')


def tide_chorister(f):
    # A lipless throat fans into a crown of outward trumpet mouths.
    for i in range(7):
        a=pi*.10+i*pi*.80/6
        end=(.38*cos(a),.015,.34*sin(a)+.02)
        start=(end[0]*.26,0,-.09)
        mid=(end[0]*.78,0,end[2]*.62)
        f.head.rod(start,mid,.034,.036,'scale')
        f.head.rod(mid,end,.038,.068,'bone')
        f.head.ell((end[0],-.027,end[2]),(.044,.024,.046),'blood',6,3)
    f.head.ell((0,-.106,-.06),(.060,.037,.090),'blood')
    for side in (-1,1):
        f.body.panel([(side*.08,-.11),(side*.29,-.03),(side*.33,-.43),
                      (side*.25,-.35),(side*.15,-.52)],.025,.038,'scale')


def choir_twin(f):
    # Side face peers out from a second neck above the low shoulder.
    f.head.rod((.06,.02,-.12),(.20,-.012,.035),.066,.052,'hide')
    f.head.ell((.204,-.017,.067),(.094,.102,.122),'bone')
    f.head.ell((.202,-.114,.045),(.042,.020,.053),'blood')
    f.head.ell((-.025,-.1,-.041),(.052,.028,.071),'blood')
    f.head.studs([(.175,-.104,.09),(.225,-.104,.09)],.015,'glass')
    f.head.hoop((.094,.047,.095),.271,.177,.017,'brass',12)
    for sign in (-1,1):
        f.body.panel([(sign*.036,-.02),(sign*.14,-.04),(sign*.19,-.64),
                      (sign*.073,-.56)],-.175,.02,'wax')


def vesper_astronomer(f):
    f.head.hoop((0,-.08,.085),.214,.218,.016,'brass',14)
    f.head.hoop((0,-.09,.066),.073,.236,.016,'steel',12)
    f.head.ell((0,-.124,.063),(.105,.055,.104),'glass',10,5)
    f.head.rod((-.181,-.114,-.031),(.18,-.114,.184),.011,.011,'brass',5)
    f.left.rod((0,0,-.23),(.03,0,.37),.023,.027,'wood')
    f.left.rod((-.042,.084,.40),(.068,-.179,.445),.058,.078,'brass')
    f.left.ell((.069,-.186,.444),(.063,.018,.061),'glass')
    f.body.panel([(-.13,-.05),(.14,-.14),(.045,-.62),(-.16,-.52)],-.108,.025,'cloth')


def thorn_abbess(f):
    hood(f.head)
    for sign in (-1,1):
        arm=[(sign*.067,.04,.10),(sign*.15,.07,.23),(sign*.23,.10,.28),
             (sign*.30,.12,.47)]
        f.head.track(arm,.029,'wood',.008)
        for i in (1,2):
            x,y,z=arm[i]
            f.head.track([(x,y,z),(x-sign*.025,y+.014,z+.08),(x+sign*.01,y,z+.15)],
                         .016,'bone',.004)
        f.body.rod((sign*.11,-.093,-.11),(sign*.30,-.03,.09),.055,.005,'wood')
    f.left.track([(0,0,-.55),(0,.02,.29),(.07,.03,.44),(.19,.03,.49),
                  (.22,.012,.41),(.17,0,.36)],.023,'wood',.008)
    f.body.panel([(-.032,-.09),(.035,-.08),(.075,-.63),(0,-.72),(-.073,-.63)],
                 -.163,.023,'blood')


def salter_of_names(f):
    # Crystalline growth spreads up one side into a cluster of square prisms.
    for x,y,z,dx,dz,r in [(.09,.01,.09,.07,.31,.086),(-.085,0,.08,-.06,.19,.065),
                           (.055,.05,.12,.015,.25,.048),(.126,0,-.04,.12,.12,.054)]:
        f.head.rod((x,y,z),(x+dx,y,z+dz),r,r*.44,'bone',4)
        f.head.rod((x+dx,y,z+dz),(x+1.11*dx,y,z+dz+.046),r*.45,.004,'glass',4)
    for i in range(4):
        f.body.rod((-.14-i*.041,-.035,-.06),(-.16-i*.050,-.035,.065+i*.047),
                   .069,.01,'stone',4)
    f.right.rod((0,0,-.11),(0,0,.035),.10,.155,'wood',9)
    f.right.ell((0,0,.021),(.135,.135,.063),'bone')
    apron(f,'hide')


def organ_votary(f):
    for i in range(7):
        x=(i-3)*.073
        z=.19+(.32-.083*abs(i-3))
        f.body.rod((x,.17,-.38),(x,.17,z),.036,.041,'brass',7)
        f.body.rod((x,.17,z-.025),(x,.17,z),.046,.047,'steel',7)
    f.body.box((0,.14,-.33),(.53,.20,.18),'wood')
    f.body.box((0,-.184,-.28),(.41,.09,.14),'wood')
    for i in range(9):
        f.body.box(((i-4)*.042,-.235,-.27),(.032,.015,.091),'bone')
    f.head.panel([(-.10,-.065),(.10,-.065),(.081,.129),(-.081,.129)],-.082,.036,'brass')
    for x in (-.046,0,.046):
        f.head.box((x,-.113,.027),(.017,.012,.094),'iron')


def night_cartographer(f):
    # Bent dividers form the wide inverted V over the surveyor's back.
    for s in (-1,1):
        f.body.rod((0,.12,.41),(s*.30,.21,-.57),.027,.014,'brass',5)
        f.body.rod((s*.30,.21,-.57),(s*.33,.22,-.73),.015,.003,'steel',5)
    f.body.ell((0,.12,.40),(.075,.053,.075),'brass',8,3)
    f.head.rod((-.058,-.094,.037),(-.077,-.177,.047),.053,.047,'brass',8)
    f.head.ell((-.077,-.18,.047),(.036,.015,.038),'glass',7,3)
    f.left.panel([(-.145,-.06),(.145,-.10),(.17,.096),(-.09,.147)],-.051,.022,'wax')
    f.right.rod((0,0,-.52),(0,0,.43),.018,.019,'wood')
    for z in (-.37,-.16,.11,.29):
        f.right.box((0,0,z),(.051,.052,.018),'bone')


def tithe_weight(f):
    f.head.ell((0,0,.02),(.16,.125,.124),'iron')
    f.head.hoop((0,-.017,.177),.071,.068,.027,'brass',8)
    f.body.box((0,-.052,-.19),(.51,.32,.33),'stone')
    for s in (-1,1):
        hand=f.right if s<0 else f.left
        hand.hoop((0,0,-.087),.066,.076,.022,'brass',8)
        hand.rod((0,0,-.35),(0,0,-.155),.155,.094,'iron',8)
        f.body.ell((s*.32,-.015,-.025),(.17,.14,.13),'iron',8,4)
    f.body.panel([(-.075,-.24),(.075,-.24),(.08,-.14),(0,-.074),(-.08,-.14)],-.224,.020,'brass')


def latch_bailiff(f):
    # The gaoler's helmet and shoulder line interlock like the teeth of a ward key.
    f.head.panel([(-.13,-.09),(-.18,.09),(-.09,.16),(.11,.15),(.16,.05),
                  (.115,-.12),(0,-.17)],-.105,.19,'iron')
    f.head.hoop((0,.005,.235),.092,.112,.027,'brass',8)
    f.head.panel([(-.105,.042),(-.018,.023),(0,.044),(.102,.055),
                  (.079,.007),(.007,-.002),(-.090,.010)],-.116,.012,'steel')
    for side in (-1,1):
        x=side*.27
        f.body.panel([(x-side*.12,-.055),(x+side*.19,-.10),(x+side*.13,.061),
                      (x+side*.033,.094)],-.126,.21,'iron')
    # Centered wax seal becomes the follow-up target after a successful guard break.
    seal=f.joint('WardSeal',f.body.pt((0,-.221,-.19)),'Chest')
    seal.ell((0,0,0),(.084,.027,.10),'blood',8,4)
    seal.panel([(-.018,-.067),(-.012,-.012),(-.029,.007),(0,.042),
                (.029,.007),(.012,-.012),(.018,-.067)],-.031,.010,'wax')
    # A broad asymmetric key bit at the upper end reads as a raised mace.
    key=f.joint('KeyBit',f.left.pt((.064,-.025,.41)),'Forearm.L')
    f.left.rod((-.016,.007,-.12),(.064,-.025,.41),.035,.035,'brass',8)
    key.panel([(-.036,-.15),(.069,-.141),(.064,-.077),(.159,-.068),
               (.161,.040),(.103,.043),(.100,.094),(-.034,.074)],-.033,.066,'steel')
    f.left.hoop((-.025,0,-.19),.061,.074,.019,'brass',8)
    # The portcullis shield has three open sights and a reinforced lower edge.
    gate=f.joint('GateGuard',f.right.origin,'Forearm.R',f.right.pt((.168,-.08,0)))
    gate.rod((-.168,.08,0),(0,-.060,0),.028,.035,'hide')
    gate.panel([(-.101,-.068),(.099,-.066),(.102,.046),
                (.024,.090),(-.081,.064)],-.122,.035,'iron')
    gate.panel([(-.184,.184),(-.173,.23),(.019,.359),(.189,.233),
                (.199,.176),(.018,.270)],-.103,.060,'iron')
    gate.panel([(-.169,-.064),(.184,-.064),(.154,-.219),(.019,-.342),
                (-.132,-.214)],-.103,.061,'iron')
    for x in (-.151,-.050,.058,.163):
        gate.rod((x,-.075,-.085),(x,-.075,.263-.40*abs(x)),.022,.018,'brass',5)
    gate.box((.003,-.085,-.061),(.363,.074,.042),'steel')


def wheel_penitent(f):
    hood(f.head,'hide')
    f.head.rod((0,-.075,-.06),(0,-.155,-.18),.073,.014,'iron')
    # Bent trailing frame doubles as a brake at each elbow.
    for s in (-1,1):
        f.body.track([(s*.09,.03,-.06),(s*.32,.13,-.23),(s*.24,.15,-.59),
                      (s*.09,.12,-.76)],.029,'iron')
    f.left.panel([(-.035,.13),(.035,.13),(.043,-.24),(.10,-.30),(-.10,-.30),
                  (-.043,-.24)],-.042,.023,'steel')
    f.right.hoop((0,0,-.09),.07,.086,.023,'brass')
    f.body.panel([(-.16,-.03),(.16,-.03),(.10,-.35),(0,-.44),(-.10,-.35)],-.113,.042,'hide')


def urn_groom(f):
    # Porcelain urn with open handles in place of a face.
    f.head.ell((0,0,.042),(.174,.154,.211),'glass',10,5)
    f.head.rod((0,0,.176),(0,0,.234),.087,.126,'brass',10)
    for s in (-1,1):
        f.head.hoop((s*.149,.004,.06),.073,.082,.020,'brass')
    f.body.rod((0,-.08,-.43),(0,-.08,-.37),.225,.221,'brass',8)
    apron(f,'wax')
    f.left.ell((0,0,-.15),(.103,.10,.156),'glass',8,4)
    f.left.rod((0,0,-.03),(0,0,.006),.049,.064,'bone',8)


def pulpit_runner(f):
    f.body.panel([(-.31,-.12),(.31,-.12),(.246,.104),(-.25,.13)],-.11,.12,'wood')
    f.body.box((0,-.184,-.02),(.52,.037,.038),'brass')
    f.body.rod((0,-.04,-.42),(0,-.04,-.12),.064,.11,'wood')
    f.head.rod((0,0,.085),(0,0,.166),.144,.09,'cloth',4)
    f.head.rod((0,0,.165),(0,.045,.235),.087,.013,'wax',4)
    for s in (-1,1):
        f.body.track([(s*.16,0,-.15),(s*.35,-.03,-.28),(s*.29,-.03,-.46)],.024,'wood')
    f.left.rod((0,0,-.24),(0,0,.18),.018,.027,'wood')
    f.left.ell((0,0,.22),(.072,.062,.061),'brass',6,3)


def wax_arbitrator(f):
    # Three seals project from a judge's scalloped comb.
    for j,x in enumerate([-.17,0,.17]):
        f.head.rod((x*.46,.03,.072),(x,.04,.19+.055*(j%2)),.039,.023,'brass')
        f.head.ell((x,.035,.219+.055*(j%2)),(.065,.03,.071),'blood')
    f.head.rod((-.12,-.107,.028),(.12,-.107,.028),.029,.029,'cloth')
    f.left.rod((0,0,-.231),(0,0,.20),.025,.035,'wood')
    f.left.rod((-.091,0,.21),(.091,0,.21),.058,.058,'brass',8)
    f.right.rod((0,0,-.19),(0,0,-.085),.105,.085,'blood',10)
    f.right.rod((0,0,-.08),(0,0,.06),.028,.031,'wood')
    apron(f,'wax')


def quay_knocker(f):
    # A dock-door knocker hangs through the lower mask like a colossal jaw.
    f.head.panel([(-.147,.13),(.14,.13),(.122,-.07),(0,-.17),(-.122,-.07)],
                 -.092,.053,'iron')
    f.head.hoop((0,-.172,-.126),.116,.129,.030,'brass',10)
    f.head.rod((-.044,-.149,-.02),(.044,-.149,-.02),.030,.030,'brass',6)
    for s in (-1,1):
        hand=f.left if s>0 else f.right
        hand.ell((0,0,-.035),(.125,.145,.16),'iron',8,4)
        hand.rod((0,0,.042),(0,0,.098),.115,.093,'brass',8)
    for j in range(3):
        f.body.box((0,-.176,-.09-j*.105),(.44-j*.043,.048,.069),'wood')


def undertow_usher(f):
    hood(f.head,'scale')
    f.head.ell((0,-.096,.02),(.105,.066,.106),'glass')
    for s in (-1,1):
        for j in range(3):
            x=s*(.09+.047*j)
            f.head.panel([(s*.06,.075-j*.036),(x+s*.10,.246-j*.052),
                          (x+s*.06,-.045-j*.026)],.011,.018,'scale')
    f.left.track([(0,0,-.47),(0,0,.33),(.07,0,.43),(.02,0,.60)],.026,'wood',.008)
    for s in (-1,1):
        f.right.track([(0,0,-.01),(s*.08,-.06,-.17),(s*.11,-.10,-.23),
                       (s*.085,-.12,-.34)],.022,'scale',.005)
    for s in (-1,1):
        f.hips.panel([(s*.05,-.06),(s*.15,-.01),(s*.37,-.63),(s*.17,-.52)],
                     .13,.036,'scale')


def hearth_chimera(f):
    f.head.box((0,-.035,.055),(.22,.22,.17),'iron')
    f.head.rod((-.045,.06,.119),(-.068,.077,.36),.061,.049,'iron',8)
    f.head.rod((.057,.07,.10),(.12,.10,.24),.047,.043,'brass',7)
    f.body.box((0,-.085,-.19),(.54,.31,.45),'iron')
    f.body.panel([(-.18,-.34),(.18,-.34),(.18,-.16),(.12,-.08),(0,-.05),
                  (-.12,-.08),(-.18,-.16)],-.249,.02,'blood')
    for x in (-.119,-.06,0,.06,.119):
        f.body.rod((x,-.254,-.334),(x,-.254,-.114+(.03 if x==0 else 0)),.013,.013,'iron',5)
    for s in (-1,1):
        f.body.rod((s*.25,.08,-.11),(s*.36,.18,.18),.074,.048,'wood')
    f.left.rod((0,0,-.36),(0,0,.20),.015,.016,'iron')
    f.left.track([(0,0,-.31),(.072,.01,-.275),(.076,.01,-.205)],.015,'iron',.007)


def velum_dancer(f):
    f.head.ell((0,-.095,.014),(.099,.047,.134),'wax')
    f.head.panel([(-.11,.125),(-.036,.14),(-.10,.28),(-.21,.33)],.013,.024,'brass')
    # Paired pleated fans alternate tall and low folds.
    for s,hand in [(-1,f.right),(1,f.left)]:
        high=.43 if s==1 else .30
        tips=[(s*(-.16),high*.64),(s*(-.085),high*.91),(s*.030,high),
              (s*.157,high*.94),(s*.267,high*.70),(s*.33,high*.44)]
        for i,(a,b) in enumerate(zip(tips,tips[1:])):
            hand.panel([(0,0),a,b],-.015+i*.005,.012,'cloth' if i%2==0 else 'wax')
            hand.rod((0,-.021,0),(a[0],-.021+i*.005,a[1]),.009,.008,'brass',5)
    f.hips.panel([(-.22,.03),(.08,-.06),(.22,-.28),(.05,-.44),
                  (-.085,-.30),(-.25,-.37)],-.09,.035,'cloth')


def cradle_widow(f):
    hood(f.head)
    f.head.panel([(-.080,.09),(.066,.111),(.088,-.028),(.025,-.174),
                  (-.054,-.118)],-.105,.019,'bone')
    # Covered basket rides high; open stays reveal the occupant's face.
    f.body.ell((0,.22,-.11),(.281,.205,.145),'wood',8,4)
    f.body.ell((0,.235,.074),(.105,.107,.12),'wax',7,4)
    for y in (.11,.29):
        f.body.track([(-.24,y,-.088),(-.21,y,.145),(-.116,y,.27),(.10,y,.29),
                      (.225,y,.134),(.24,y,-.088)],.020,'wood')
    f.body.panel([(-.21,.095),(.20,.101),(.14,.27),(-.15,.27)],.22,.08,'cloth')
    for s in (-1,1):
        f.body.rod((s*.13,-.11,-.05),(s*.09,-.13,-.42),.028,.034,'hide')


def knuckle_pilgrim(f):
    # Long forearms support the body in a hunched, almost quadrupedal stance.
    for sign,hand in [(1,f.left),(-1,f.right)]:
        hand.ell((0,-.019,-.02),(.118,.121,.088),'hide')
        for j in range(3):
            hand.rod(((j-1)*.052,-.045,-.038),((j-1)*.061,-.093,-.152),
                     .034,.022,'bone')
        hand.rod((sign*.077,-.017,-.01),(sign*.107,-.115,-.075),.041,.023,'hide')
    f.head.ell((0,-.124,-.055),(.148,.12,.092),'bone')
    f.head.rod((-.095,-.192,-.079),(-.091,-.22,-.002),.026,.005,'bone')
    f.head.rod((.095,-.192,-.079),(.091,-.22,-.002),.026,.005,'bone')
    f.body.ell((0,.105,.005),(.234,.252,.26),'hide')
    for j in range(4):
        f.body.rod((0,.16,.18-j*.12),(0,.28,.26-j*.141),.057,.018,'bone',5)


def mirrorgraft(f):
    # A choir of cranial mirrors gathers light into a split central iris.
    h=f.head
    for i,(x,y,z,rx,rz) in enumerate([(-.24,-.025,.17,.101,.115),
                                       (.01,.035,.34,.104,.133),
                                       (.225,-.014,.215,.100,.119)]):
        h.rod((x*.28,.028,-.015),(x,y,z),.052,.036,'hide')
        socket=f.joint(f'ChoirEye{i+1}',h.pt((x,y,z)),'Head')
        socket.ell((0,0,0),(rx,.061,rz),'bone',8,4)
        socket.ell((0,-.047,0),(rx*.73,.03,rz*.74),'glass',7,4)
        socket.ell((0,-.07,0),(.022,.014,.043),'iron',6,3)
    iris=f.joint('ReturnIris',h.pt((0,-.152,.016)),'Head')
    iris.ell((0,0,0),(.113,.063,.104),'blood',9,4)
    iris.ell((0,-.050,0),(.049,.022,.057),'wax',7,4)
    # The two mirrored shutters meet across the iris then fold into edge-on fins.
    for s,side in [(-1,'R'),(1,'L')]:
        hinge=f.joint('MirrorLid.'+side,h.pt((s*.122,-.231,.016)),'Head')
        panel=[(s*x,z) for x,z in [(-.123,-.103),(-.123,.108),(-.061,.141),
                                    (.010,.093),(.012,-.064),(-.054,-.139)]]
        hinge.panel(panel,-.012,.025,'glass')
        hinge.rod((0,0,-.092),(0,0,.101),.016,.016,'brass')
        hinge.rod((-s*.118,-.012,-.098),(-s*.118,-.012,.104),.008,.008,'steel',5)
    # Reflective rags continue the fractured contour down the left sleeve.
    for i in range(4):
        f.right.panel([(-.036,.016),(i*.040+.008,-.048),(-.12+i*.076,-.24-.054*(i%2))],
                      -.035+i*.011,.017,'glass')
    for side in (-1,1):
        f.body.panel([(side*.034,.003),(side*.208,-.037),(side*.153,-.19),
                      (side*.055,-.39)],-.145,.024,'velvet')


def scarlet_almoner(f):
    hood(f.head,'cloth')
    f.head.panel([(-.071,.086),(.069,.079),(.049,-.083),(0,-.146),(-.055,-.081)],
                 -.113,.024,'wax')
    # A wide collection bowl spills an ossified cascade of coins.
    f.left.rod((0,0,-.045),(0,0,.061),.072,.158,'brass',9)
    f.left.ell((0,0,.042),(.139,.139,.037),'blood')
    for i in range(5):
        x=.133+.044*sin(i*.85)
        f.left.rod((x,-.017,.057-i*.056),(x,-.035,.051-i*.056),
                   .029,.029,'brass',7)
    f.right.hoop((0,0,-.079),.079,.09,.021,'iron',8)
    f.right.ell((0,0,-.177),(.08,.08,.122),'hide',7,4)
    apron(f,'blood')
    f.body.ell((0,-.204,-.13),(.046,.017,.064),'brass',7,3)


def ossuary_surrogate(f):
    # A marionette frame with a visible yoke and four taut suspension wires.
    f.body.box((0,.105,.49),(.82,.064,.065),'wood')
    f.body.box((0,.105,.16),(.062,.067,.65),'wood')
    for s in (-1,1):
        f.body.rod((s*.35,.103,.463),(s*.28,.015,-.076),.008,.008,'iron',4)
        f.body.rod((s*.17,.104,.463),(s*.11,-.03,-.25),.008,.008,'iron',4)
    f.head.ell((0,-.082,-.045),(.095,.073,.073),'wood')
    f.head.box((0,-.135,-.08),(.134,.048,.051),'wax')
    for i in range(4):
        x=.13-.018*i
        f.body.track([(-x,-.08,-.09-i*.077),(-x*.64,-.16,-.125-i*.068),
                      (x*.64,-.16,-.125-i*.068),(x,-.08,-.09-i*.077)],.017,'bone')
    f.left.hoop((0,-.03,-.079),.06,.071,.016,'brass',8)


def last_archivist(f):
    hood(f.head,'hide')
    f.head.ell((-.060,-.107,.036),(.058,.033,.060),'glass')
    # Rotating catalogue tower with shelves and ranked book spines.
    f.body.box((0,.245,-.055),(.45,.23,.65),'wood')
    for z in (-.38,-.12,.13,.38):
        f.body.box((0,.24,z),(.55,.34,.035),'brass')
    for j in range(3):
        for i in range(5):
            z=-.253+j*.25
            x=-.174+.085*i
            f.body.box((x,.22,z),(.062,.31,.168+.019*((i+j)%3)),
                       ('hide','cloth','wax')[(2*i+j)%3])
    f.left.box((0,-.08,-.01),(.285,.1,.217),'hide')
    f.left.box((0,-.135,-.01),(.235,.018,.175),'wax')
    f.right.rod((0,0,-.17),(-.07,0,.19),.016,.035,'brass')


# Peak of the encounter tell in world rest axes, in degrees. Attack timing is
# baked by the shared exporter. Each accent follows the modeled implement.
OMENS = {
    'ink_surgeon': {'Head':(16,0,-12),'Forearm.R':(-36,12,-17),'Arm.L':(4,0,13)},
    'flue_keeper': {'Chest':(-6,-3,-9),'Forearm.L':(-24,0,12),'Head':(13,0,-16)},
    'cistern_diver': {'Chest':(10,0,-12),'Forearm.R':(-29,12,9),'Head':(-14,0,12)},
    'marrow_notary': {'Forearm.L':(-23,-14,6),'Head':(20,3,10),'Forearm.R':(-9,0,5)},
    'carrion_chandler': {'Chest':(0,-12,4),'Forearm.R':(-31,-6,-8),'Head':(-14,8,2)},
    'mortuary_bellows': {'Chest':(22,0,-8),'Head':(-20,0,8),'Arm.R':(-25,4,12)},
    'glass_lecturer': {'Arm.L':(-14,4,14),'Forearm.R':(-33,-6,3),'Head':(-12,-8,-9)},
    'vestry_porter': {'Chest':(24,9,0),'Head':(-18,-7,9),'Arm.R':(19,0,-11)},
    'shutter_saint': {'Arm.L':(-9,24,-18),'Arm.R':(-9,-24,18),'Head':(-14,0,0)},
    'tide_chorister': {'Head':(-25,0,0),'Arm.L':(-6,-18,12),'Arm.R':(-6,18,-12)},
    'choir_twin': {'Head':(-10,7,-24),'Arm.R':(-25,-5,-10),'Chest':(0,0,11)},
    'vesper_astronomer': {'Head':(-22,0,-15),'Forearm.L':(-30,18,3),'Chest':(-8,8,13)},
    'thorn_abbess': {'Head':(14,4,-8),'Arm.L':(-39,1,-8),'Forearm.R':(-10,8,-25)},
    'salter_of_names': {'Forearm.R':(-38,2,-11),'Head':(18,-4,8),'Chest':(6,4,-9)},
    'organ_votary': {'Head':(-18,2,0),'Forearm.R':(-17,0,-16),'Forearm.L':(-20,0,14)},
    'night_cartographer': {'Head':(16,2,24),'Arm.R':(-29,0,14),'Forearm.L':(-20,0,-7)},
    'tithe_weight': {'Chest':(7,-11,-6),'Arm.L':(-36,0,-16),'Arm.R':(18,0,10)},
    'latch_bailiff': {'Chest':(0,0,-13),'Arm.L':(-19,10,-18),'Forearm.L':(-23,17,-12),
                      'Arm.R':(-6,-12,-13),'Forearm.R':(-4,6,-28),'GateGuard':(0,0,-35),
                      'Head':(-5,2,13),'WardSeal':(0,0,0),'KeyBit':(0,0,0)},
    'wheel_penitent': {'Chest':(18,-9,5),'Forearm.L':(-32,-4,-7),'Arm.R':(20,10,4)},
    'urn_groom': {'Head':(0,-9,22),'Forearm.L':(-31,0,-13),'Chest':(-8,2,4)},
    'pulpit_runner': {'Arm.L':(-3,-22,-12),'Thigh.R':(-21,0,0),'Head':(17,0,-8)},
    'wax_arbitrator': {'Forearm.L':(29,0,15),'Head':(-11,0,13),'Forearm.R':(-18,0,4)},
    'quay_knocker': {'Chest':(13,-6,14),'Arm.R':(20,0,10),'Forearm.L':(-27,0,7)},
    'undertow_usher': {'Head':(-10,-10,8),'Arm.R':(-13,6,-22),'Forearm.L':(-36,8,2)},
    'hearth_chimera': {'Chest':(-17,0,8),'Head':(-9,0,-14),'Arm.L':(-26,-7,-5)},
    'velum_dancer': {'Arm.L':(-13,-23,23),'Arm.R':(12,21,12),'Chest':(0,-9,-15)},
    'cradle_widow': {'Chest':(18,-8,8),'Arm.R':(-31,10,5),'Head':(-14,7,20)},
    'knuckle_pilgrim': {'Chest':(-18,0,10),'Arm.L':(-19,9,-8),'Head':(-18,5,-10)},
    'mirrorgraft': {'Head':(-3,0,0),'Chest':(0,0,0),'MirrorLid.L':(0,0,79),
                    'MirrorLid.R':(0,0,-79),'ReturnIris':(0,0,0),'ChoirEye1':(0,0,12),
                    'ChoirEye2':(-7,0,0),'ChoirEye3':(0,0,-12),'Forearm.L':(-15,7,-10)},
    'scarlet_almoner': {'Forearm.L':(-21,5,-26),'Head':(17,8,12),'Chest':(5,-10,0)},
    'ossuary_surrogate': {'Head':(23,11,-10),'Arm.L':(-21,-18,1),'Forearm.R':(-35,0,15)},
    'last_archivist': {'Head':(17,3,14),'Arm.R':(-29,6,16),'Chest':(6,1,-11)},
}


# Explicit dispatch leaves the generator stable when adding helpers.
RECIPES = [
    ('Ink Surgeon',ink_surgeon), ('Flue Keeper',flue_keeper),
    ('Cistern Diver',cistern_diver), ('Marrow Notary',marrow_notary),
    ('Carrion Chandler',carrion_chandler), ('Mortuary Bellows',mortuary_bellows),
    ('Glass Lecturer',glass_lecturer), ('Vestry Porter',vestry_porter),
    ('Shutter Saint',shutter_saint), ('Tide Chorister',tide_chorister),
    ('Choir Twin',choir_twin), ('Vesper Astronomer',vesper_astronomer),
    ('Thorn Abbess',thorn_abbess), ('Salter of Names',salter_of_names),
    ('Organ Votary',organ_votary), ('Night Cartographer',night_cartographer),
    ('Tithe Weight',tithe_weight), ('Latch Bailiff',latch_bailiff),
    ('Wheel Penitent',wheel_penitent), ('Urn Groom',urn_groom),
    ('Pulpit Runner',pulpit_runner), ('Wax Arbitrator',wax_arbitrator),
    ('Quay Knocker',quay_knocker), ('Undertow Usher',undertow_usher),
    ('Hearth Chimera',hearth_chimera), ('Velum Dancer',velum_dancer),
    ('Cradle Widow',cradle_widow), ('Knuckle Pilgrim',knuckle_pilgrim),
    ('Mirrorgraft',mirrorgraft), ('Scarlet Almoner',scarlet_almoner),
    ('Ossuary Surrogate',ossuary_surrogate), ('Last Archivist',last_archivist),
]
ROSTER = {make.__name__: name for name,make in RECIPES}
_RECIPES = {make.__name__: make for _,make in RECIPES}


def build(asset_id):
    figure = Figure(asset_id)
    _RECIPES[asset_id](figure)
    figure.k.motion.update(OMENS[asset_id])
    return figure.k
