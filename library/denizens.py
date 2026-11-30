"""The inhabitants of the drowned infirmary.

Dimensions are metres. Front is -Y. Profiles determine the supporting anatomy;
each named enemy then receives an authored face, implement and garment or shell.
Motion pivots remain in world rest space for the shared rigid-joint baker.
"""
from dataclasses import dataclass
from math import cos, pi, sin

from .kit import Kit, cross, planar, unit
from .ward_pigments import VESTMENTS, cloth, skin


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
    'mortuary_bellows': Anatomy(.72,1.36,.31,.22,.22,.66,.21,'stride','hide','hide','iron'),
    'glass_lecturer': Anatomy(1.09,1.64,.19,.13,.01,.69,.11,'stilts','glass','cloth','glass'),
    'vestry_porter': Anatomy(.69,1.23,.35,.20,.27,.59,.23,'stride','hide','hide','bone'),
    'choir_twin': Anatomy(.86,1.42,.31,.18,.07,.64,.18,'cassock','bone','cloth','hide'),
    'vesper_astronomer': Anatomy(.99,1.51,.19,.12,.02,.65,.12,'stilts','bone','cloth','steel'),
    'night_cartographer': Anatomy(.99,1.43,.19,.13,.23,.69,.25,'stride','bone','hide','bone'),
    'tithe_weight': Anatomy(.56,1.16,.35,.24,.03,.55,.30,'greaves','stone','iron','iron'),
    'latch_bailiff': Anatomy(.87,1.51,.30,.16,.02,.63,.20,'greaves','hide','iron','iron'),
    'wheel_penitent': Anatomy(.76,1.24,.24,.13,.19,.71,.17,'wheel','bone','hide','bone'),
    'urn_groom': Anatomy(.71,1.17,.29,.19,.10,.60,.19,'cassock','wax','cloth','glass'),
    'wax_arbitrator': Anatomy(.70,1.34,.32,.18,.00,.56,.24,'cassock','wax','iron','wax'),
    'quay_knocker': Anatomy(.69,1.26,.34,.21,.20,.75,.22,'stride','hide','iron','iron'),
    'undertow_usher': Anatomy(.73,1.35,.25,.15,.00,.66,.13,'train','scale','cloth','glass'),
    'velum_dancer': Anatomy(.97,1.46,.18,.12,.03,.68,.28,'stride','wax','cloth','wax'),
    'knuckle_pilgrim': Anatomy(.55,1.15,.34,.22,.27,.98,.24,'stride','hide','hide','bone'),
    'mirrorgraft': Anatomy(.96,1.47,.27,.15,.02,.71,.18,'stilts','glass','steel','glass'),
    'scarlet_almoner': Anatomy(.75,1.36,.28,.18,.08,.55,.16,'cassock','blood','cloth','bone'),
    'ossuary_surrogate': Anatomy(.92,1.41,.19,.12,.01,.72,.20,'stilts','bone','bone','bone'),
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

    def sinew(self, points, radii, mat='blood', sides=7):
        """Sweep a tapered cord through its attachment, belly and insertion."""
        self.k.use(self.part)
        vertices=[]
        faces=[]
        uv=[]
        normal=None
        for i,(p,r) in enumerate(zip(points,radii,strict=True)):
            a,b=points[max(0,i-1)],points[min(len(points)-1,i+1)]
            axis=unit(tuple(y-x for x,y in zip(a,b)))
            if normal is None:
                normal=unit(cross(axis,(0,1,0) if abs(axis[1])<.85 else (1,0,0)))
            tangent=unit(cross(axis,normal))
            normal=unit(cross(tangent,axis))
            for j in range(sides):
                angle=2*pi*j/sides
                vertices.append(self.pt(tuple(p[k]+r*(normal[k]*cos(angle)+tangent[k]*sin(angle))
                                              for k in range(3))))
                if i:
                    a=(i-1)*sides; b=i*sides; h=(j+1)%sides
                    faces.append((a+j,a+h,b+h,b+j))
                    uv.append([(u/sides,v/(len(points)-1)) for u,v in
                               [(j,i-1),(j+1,i-1),(j+1,i),(j,i)]])
        for face in [list(reversed(range(sides))),list(range(len(vertices)-sides,len(vertices)))]:
            faces.append(face)
            uv.append(planar([vertices[j] for j in face]))
        self.k.add(vertices,faces,mat,uv)

    def mouth(self, point, width, height, depth, mat='blood', teeth=0):
        """A rolled lip and a recessed throat facing the player along -Y."""
        x,y,z=point
        self.k.use(self.part)
        n=12
        vertices=[]
        for radius,forward in [(1.,0),(.94,.78),(.73,1.),(.61,.13)]:
            for j in range(n):
                angle=2*pi*j/n
                vertices.append(self.pt((x+width*radius*cos(angle)*(1+.16*sin(angle)),
                                         y-depth*forward,z+height*radius*sin(angle))))
        faces=[];uv=[]
        for row in range(3):
            for j in range(n):
                h=(j+1)%n
                faces.append((row*n+j,row*n+h,(row+1)*n+h,(row+1)*n+j))
                uv.append([(u/n,v/3) for u,v in [(j,row),(j+1,row),(j+1,row+1),(j,row+1)]])
        self.k.add(vertices,faces,mat,uv)
        self.k.add(vertices[-n:],[tuple(range(n))],'velvet')
        for j in range(teeth):
            a=(j+.5)*pi/teeth
            dx=width*.73*cos(a); dz=height*.75*sin(a)
            self.rod((x+dx,y-depth*.84,z+dz),(x+dx*.89,y-depth*.75,z+dz*.32),
                     min(width,height)*.105,.0015,'bone',5)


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
    'ink_surgeon': ('present','beckon'),
    'flue_keeper': ('present','drag'),
    'cistern_diver': ('rest','guard'),
    'mortuary_bellows': ('brace','present'),
    'glass_lecturer': ('high','present'),
    'vestry_porter': ('clutch','drag'),
    'choir_twin': ('clutch','high'),
    'vesper_astronomer': ('present','guard'),
    'night_cartographer': ('present','rest'),
    'tithe_weight': ('brace','rest'),
    'latch_bailiff': ('high','guard'),
    'wheel_penitent': ('brace','drag'),
    'urn_groom': ('present','clutch'),
    'wax_arbitrator': ('high','present'),
    'quay_knocker': ('guard','brace'),
    'undertow_usher': ('present','beckon'),
    'velum_dancer': ('high','beckon'),
    'knuckle_pilgrim': ('crawl','crawl'),
    'mirrorgraft': ('present','beckon'),
    'scarlet_almoner': ('present','drag'),
    'ossuary_surrogate': ('rest','brace'),
}


# Hand poses follow the section through the implement at each wrist socket.
GRASPS = {
    'ink_surgeon': ('pinch','scissors'), 'flue_keeper': ('shaft','open'),
    'cistern_diver': ('open','nozzle'), 'mortuary_bellows': ('pinch','nozzle'),
    'glass_lecturer': ('open','shaft'), 'vestry_porter': ('cradle','ring'),
    'choir_twin': ('open','open'), 'vesper_astronomer': ('shaft','cradle'),
    'night_cartographer': ('cradle','shaft'), 'tithe_weight': ('ring','ring'),
    'latch_bailiff': ('shaft','nozzle'), 'wheel_penitent': ('shaft','ring'),
    'urn_groom': ('cradle','pinch'), 'wax_arbitrator': ('shaft','shaft'),
    'quay_knocker': ('fist','fist'), 'undertow_usher': ('shaft','open'),
    'velum_dancer': ('pinch','pinch'), 'knuckle_pilgrim': ('fist','fist'),
    'mirrorgraft': ('open','open'), 'scarlet_almoner': ('cradle','ring'),
    'ossuary_surrogate': ('ring','open'),
}


def grasp(socket, sign, pose, skin):
    # Fingers wind around the anchored handle. The open palm fans outward;
    # a bowl rests across four flexed fingertips with its mass above the hand.
    deep = pose in ('cradle','open','pinch','scissors')
    x = .021 if deep else .030
    socket.ell((sign*x,.008,.001),(.040,.041,.064),skin,7,4)
    for digit in range(4):
        z=.033-digit*.020
        length=(1.,1.12,1.04,.81)[digit]
        if deep:
            spread=(digit-1.5)*(.020 if pose=='open' else .011)
            flex={'open':-.082,'cradle':.030,'pinch':-.014,'scissors':.032}[pose]
            pts=[(.027,-.012,z),(.045+spread,-.033,z-.032*length),
                 (.035+spread,-.055*length,z+flex*length)]
            if pose=='cradle':
                pts[-1]=(.052+spread,-.045*length,z+.037)
        else:
            radius={'shaft':.029,'ring':.021,'nozzle':.044,'fist':.019}[pose]
            pts=[(.029,-.006,z),(.014,-radius-.014,z-.008),
                 (-radius+.005,-radius*.58,z-.012),(-radius,0,z-.012)]
        socket.sinew([(sign*a,b,c) for a,b,c in pts],
                     [.013,.011,.006] if deep else [.014,.012,.009,.005],skin,5)
    socket.sinew([(sign*.036,.022,.041),(sign*.007,.037,.056),
                  (-sign*.020,.019,.042),(-sign*.022,-.004,.027)],
                 [.018,.017,.012,.007],skin,5)


def ribcage(socket, profile):
    p=profile
    # Sloping clavicles, deep sternum and an iliac pinch between the last
    # floating rib and the pelvis. Long-robed and plated figures carry their
    # centre of mass at different heights.
    waist = {'greaves':.76,'cassock':.83,'stilts':.43,'wheel':.53,
             'train':.69,'stride':.57}[p.legs]
    bottom=p.hip-p.chest
    rings=[(bottom,.60,.80),(bottom*.77,waist,.78),(bottom*.46,.83,1.02),
           (-.14,1.03,1.09),(-.065,1.04,.95),(.008,.76,.69),(.052,.33,.45)]
    vertices=[]
    sides=10
    for height,width,depth in rings:
        for i in range(sides):
            a=2*pi*i/sides
            y=p.lean*max(0,height/bottom)+p.girth*depth*sin(a)
            z=height-.035*abs(cos(a)) if height>=-.065 else height
            vertices.append(socket.pt((p.span*width*cos(a),y,z)))
    faces=[tuple(reversed(range(sides)))]
    for row in range(len(rings)-1):
        for j in range(sides):
            a=row*sides+j; b=row*sides+(j+1)%sides
            faces.append((a,b,b+sides,a+sides))
    faces.append(tuple(range(len(vertices)-sides,len(vertices))))
    socket.k.use(socket.part)
    socket.k.add(vertices,faces,p.coat)


class Figure:
    def __init__(self, asset_id):
        p=PROFILES[asset_id]
        self.gestures=STANCE[asset_id]
        self.grasps=GRASPS[asset_id]
        k=self.k=Kit()
        self.pigments=VESTMENTS.get(asset_id)
        self.p=p
        hip=(0,0,p.hip)
        chest=(0,-p.lean,p.chest)
        skull=(0,-p.lean-.055,p.chest+.215)
        self.ground=self.joint('Root',(0,0,0))
        self.hips=self.joint('Hips',hip,'Root')
        first=len(k.verts)
        self.hips.ell((0,0,0),(p.span*.8,p.girth,.13),p.coat)
        self.body=self.joint('Chest',hip,'Hips',chest)
        b=self.body
        ribcage(b,p)
        cloth(k,first,self.pigments)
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
            first=len(self.k.verts)
            flare=p.span*(1.31 if p.legs=='train' else 1.1)
            self.hips.rod((0,.026,-.72*p.hip),(0,0,.025),flare,p.span*.68,p.coat,10)
            hem=-.79*p.hip
            for side in (-1,1):
                self.hips.panel([(side*.025,-.04),(side*p.span*.56,.03),
                                 (side*flare*.84,hem),(side*.095,hem+.05)],
                                -.118,.035,'hide' if p.legs=='train' else p.coat)
            cloth(self.k,first,self.pigments)
        for sign,side in [(-1,'R'),(1,'L')]:
            h=(sign*p.stance*.64,0,p.hip)
            knee=(sign*p.stance,-.08*sign-.07,p.hip*.51)
            ankle=(sign*p.stance,.075*sign,.10)
            thigh=self.joint('Thigh.'+side,h,'Hips')
            first=len(self.k.verts)
            self.k.limb(h,knee,p.girth*.58,p.girth*.39,p.coat,7)
            cloth(self.k,first,self.pigments)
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
            first=len(self.k.verts)
            self.k.limb(shoulder,elbow,p.girth*.60,.060,p.coat,7)
            self.k.ell(shoulder,(p.girth*.64,p.girth*.66,p.girth*.66),p.coat,7,4)
            cloth(self.k,first,self.pigments)
            socket=self.joint('Forearm.'+side,elbow,'Arm.'+side,hand)
            first=len(self.k.verts)
            self.k.limb(elbow,hand,.058,.044,p.flesh,7)
            grasp(socket,sign,self.grasps[len(hands)],p.flesh)
            skin(self.k,first,self.pigments,elbow,hand)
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
    # A retractor has pulled one cheek out into the silhouette. The exposed
    # wet tissue returns to the beak instead of following the cutting arm.
    f.head.sinew([(-.066,-.112,.067),(-.144,-.137,.082),(-.202,-.118,.031),
                  (-.156,-.143,-.053),(-.053,-.171,-.081)],[.025,.030,.018,.021,.014])
    f.head.rod((-.195,-.12,.029),(-.245,-.092,.104),.014,.008,'steel')
    f.body.mouth((.065,-.157,-.25),.074,.115,.033,'hide',4)
    for s in (-1,1):
        f.body.sinew([(s*.09,-.12,-.040),(s*.181,-.143,-.09),(s*.167,-.146,-.21),
                      (s*.089,-.144,-.31)],[.052,.036,.021,.009],'wax')


def flue_keeper(f):
    f.head.rod((0,0,.085),(0,.025,.28),.19,.096,'iron',8)
    beak(f.head,.07,'iron')
    for side in (-1,1):
        f.body.rod((side*.115,.09,-.37),(side*.115,.15,.26),.065,.054,'brass')
        f.body.rod((side*.115,.15,.25),(side*.16,.21,.31),.055,.063,'iron')
    f.left.track([(0,0,-.22),(0,0,.65),(.06,0,.75),(.24,0,.75),(.26,0,.64)],.019,'iron')
    lamp(f.left,(.26,0,.53))
    # Two soot-blackened air sacs feed the high stacks from the neck.
    for s in (-1,1):
        f.head.mouth((s*.135,-.066,.099),.065,.077,.072,'hide')
        f.body.sinew([(s*.052,-.079,.11),(s*.15,-.135,.048),(s*.224,-.121,-.14),
                      (s*.242,-.065,-.25),(s*.195,.035,-.32)],
                     [.038,.049,.069,.050,.014],'choir_flesh')
    f.head.panel([(-.133,.071),(-.236,.17),(-.188,.229),(-.095,.139)],-.039,.046,'iron')


def cistern_diver(f):
    f.head.ell((0,0,.025),(.207,.181,.20),'brass',10,5)
    f.head.ell((0,-.169,.045),(.129,.038,.113),'glass')
    f.head.hoop((0,-.188,.047),.132,.115,.020,'iron',10)
    for s in (-1,1):
        f.head.rod((s*.049,-.205,-.049),(s*.049,-.205,.135),.009,.009,'brass',5)
        f.body.ell((s*.13,.13,-.19),(.085,.11,.30),'iron',8,4)
    f.left.track([(0,0,0),(.16,-.05,-.03),(.21,0,-.21),(.12,.095,-.28)],.032,'hide')
    f.right.rod((0,.05,-.105),(0,-.23,.18),.047,.027,'brass')
    # The porthole stays open between two branchial baskets pushed out
    # through the sides of the brass helmet.
    for s in (-1,1):
        f.head.ell((s*.178,-.032,.025),(.073,.077,.122),'choir_flesh',9,5)
        for i in range(3):
            z=.088-.065*i
            f.head.sinew([(s*.151,-.103,z),(s*.225,-.109,z+.019),
                           (s*(.254-.006*i),-.070,z-.014),(s*.232,-.034,z-.051)],
                          [.022,.018,.013,.004],'bone')
    f.right.mouth((0,-.218,.175),.048,.051,.033,'blood')


def mortuary_bellows(f):
    f.head.box((0,-.092,-.025),(.176,.105,.115),'iron')
    for s in (-1,1):
        f.head.track([(s*.066,-.145,-.015),(s*.15,-.18,-.10),(s*.22,-.13,-.22)],.031,'hide')
    for i in range(6):
        f.body.ell((0,.145,-.47+i*.106),(.25-.014*abs(i-3),.21,.068),
                   'hide' if i%2 else 'brass',8,3)
    f.right.rod((0,0,-.04),(-.03,-.26,.12),.08,.06,'brass')
    f.right.rod((-.03,-.26,.12),(-.04,-.37,.16),.06,.10,'iron')
    # The leather bellows are wrapped around two living, pleated lungs.
    for s in (-1,1):
        f.body.ell((s*.216,-.081,-.21),(.124,.116,.223),'choir_flesh',9,5)
        for j in range(3):
            z=-.069-j*.088
            f.body.sinew([(s*.104,-.180,z),(s*.225,-.207,z-.020),(s*.333,-.113,z-.066)],
                         [.024,.019,.009],'bone')
    f.head.mouth((0,-.148,-.067),.078,.077,.055,'hide',5)


def glass_lecturer(f):
    f.head.hoop((0,0,.035),.198,.248,.018,'brass',12)
    for s in (-1,1):
        f.head.panel([(s*.05,.08),(s*.14,.015),(s*.21,.27)],.01,.035,'glass')
    f.body.panel([(-.16,0),(-.07,-.41),(0,-.51),(.073,-.41),(.16,0)],-.10,.025,'glass')
    f.right.track([(0,0,-.39),(0,0,.42),(-.07,0,.54),(0,0,.67),
                   (.07,0,.54),(0,0,.42)],.018,'brass')
    f.right.ell((0,0,.54),(.038,.045,.073),'glass')
    # The cranial plates have split like an ampoule. A single extended
    # vitreous lobe is held between the two edges.
    f.head.sinew([(-.063,-.083,.059),(-.113,-.093,.143),(-.101,-.06,.203),
                  (-.042,-.025,.231)],[.035,.061,.041,.010],'choir_flesh')
    f.head.panel([(-.143,.065),(-.086,.082),(-.162,.249),(-.195,.217)],-.090,.024,'glass')
    f.head.panel([(-.095,.152),(-.056,.130),(-.035,.262),(-.077,.234)],-.026,.023,'ceramic')
    f.right.mouth((0,-.047,.536),.035,.053,.02,'glass')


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
    # The peaked case pulls on living shoulder straps. Finger bones of
    # a second body curl down over its roof on either side of the carrier.
    for s in (-1,1):
        f.body.sinew([(s*.21,.187,.28),(s*.29,.10,.22),(s*.31,-.034,.07),
                      (s*.226,-.201,-.063),(s*.141,-.218,-.32)],
                     [.050,.068,.060,.039,.019],'choir_flesh')
        for j in range(3):
            x=s*(.15+.045*j)
            f.body.sinew([(x*.84,.23,.32),(x,.158,.346-.036*j),
                          (x+s*.024,.117,.275-.035*j)],[.024,.022,.009],'bone')
    f.head.mouth((0,-.121,-.08),.066,.067,.045,'hide')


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
    # The two voices share a branching windpipe; the smaller singer has
    # its own lip and a real dark throat under the halo.
    f.head.mouth((.201,-.124,.039),.064,.067,.033,'choir_flesh',4)
    f.head.mouth((-.025,-.123,-.048),.064,.082,.045,'hide',5)
    for s,x in [(-1,-.025),(1,.20)]:
        f.head.sinew([(x,-.103,-.064),(x*.88,-.102,-.119),
                      (.063+s*.022,-.064,-.192),(.034,-.037,-.238)],
                     [.031,.039,.028,.021],'choir_flesh')


def vesper_astronomer(f):
    f.head.hoop((0,-.08,.085),.214,.218,.016,'brass',14)
    f.head.hoop((0,-.09,.066),.073,.236,.016,'steel',12)
    f.head.ell((0,-.124,.063),(.105,.055,.104),'glass',10,5)
    f.head.rod((-.181,-.114,-.031),(.18,-.114,.184),.011,.011,'brass',5)
    f.left.rod((0,0,-.23),(.03,0,.37),.023,.027,'wood')
    f.left.rod((-.042,.084,.40),(.068,-.179,.445),.058,.078,'brass')
    f.left.ell((.069,-.186,.444),(.063,.018,.061),'glass')
    f.body.panel([(-.13,-.05),(.14,-.14),(.045,-.62),(-.16,-.52)],-.108,.025,'cloth')
    # Four scleral muscles suspend the telescope eye in the existing
    # sighting ring. The pupil remains visible down the instrument axis.
    for s in (-1,1):
        f.head.sinew([(s*.064,-.154,.101),(s*.137,-.116,.153),
                      (s*.192,-.079,.149),(s*.203,-.074,.097)],
                     [.021,.032,.017,.009],'choir_flesh')
        f.head.sinew([(s*.061,-.147,.025),(s*.113,-.116,-.036),
                      (s*.144,-.077,-.092)],[.018,.023,.009],'wax')
    f.head.ell((0,-.179,.065),(.018,.010,.040),'velvet',7,4)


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
    # A loose sheet of skin hangs from the dividers. Three vertebral
    # notches put a hard scale against its torn hem.
    f.body.panel([(-.19,.23),(-.068,.31),(.05,.27),(.25,-.36),
                  (.15,-.31),(.12,-.48),(-.013,-.29)],.117,.024,'parchment')
    for i in range(3):
        f.body.ell((-.092+i*.056,.118,.206-i*.142),(.037,.031,.043),'bone',7,3)
    f.head.sinew([(-.099,-.131,.05),(-.149,-.12,.084),(-.165,-.026,.053),
                  (-.143,.01,-.065)],[.021,.035,.022,.009],'blood')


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
    # One side of the stone slab has slipped off the enlarged heart.
    # Its calcified cage ends in separate fingers above the bronze tally.
    f.body.ell((-.202,-.167,-.185),(.123,.102,.164),'choir_flesh',9,5)
    for j in range(3):
        z=-.054-.079*j
        f.body.sinew([(-.30,-.126,z),(-.315,-.196,z-.029),
                      (-.241,-.260,z-.062),(-.169,-.266,z-.081)],
                     [.032,.026,.021,.007],'bone')
    f.left.sinew([(-.041,-.058,-.04),(-.091,-.028,-.139),(-.088,-.070,-.23)],
                 [.035,.052,.017],'blood')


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
    # The seal is exposed through two lips of ossified armour. Their tips
    # turn away from the central wax strike surface.
    for s in (-1,1):
        f.body.sinew([(s*.094,-.132,.023),(s*.153,-.170,-.071),
                      (s*.135,-.216,-.171),(s*.109,-.208,-.254)],
                     [.031,.038,.024,.008],'bone')
        f.head.sinew([(s*.127,-.091,-.044),(s*.158,-.094,-.118),
                      (s*.109,-.087,-.202)],[.023,.032,.012],'choir_flesh')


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
    # A pelvis of raw tendons is wound around the axle like a drive belt.
    for s in (-1,1):
        f.hips.sinew([(s*.092,-.079,.018),(s*.178,-.105,-.136),
                      (s*.162,-.103,-.299),(s*.061,-.094,-.375)],
                     [.042,.056,.036,.014],'choir_flesh')
        f.body.sinew([(s*.153,-.082,-.106),(s*.202,-.102,-.217),
                      (s*.132,-.151,-.334)],[.027,.036,.009],'bone')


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
    # The hollow urn has become a nest. One pale stalk peers back from
    # the broken cheek and two blind feelers curl over its lip.
    f.head.mouth((-.062,-.130,.049),.073,.107,.037,'ceramic')
    f.head.sinew([(-.079,-.144,.021),(-.106,-.195,.072),
                  (-.160,-.203,.146),(-.183,-.172,.171)],
                 [.021,.027,.019,.007],'choir_flesh')
    f.head.ell((-.178,-.181,.170),(.032,.022,.027),'wax',7,4)
    for s in (-1,1):
        f.head.sinew([(s*.032,-.036,.198),(s*.104,-.060,.256),
                      (s*.155,-.063,.222),(s*.151,-.048,.180)],
                     [.018,.015,.011,.004],'blood')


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
    # The judge's speaking mouth sags into a wax impression; the thumb
    # of its stamping hand has grown a second, smaller signet.
    f.head.mouth((.021,-.115,-.076),.077,.087,.035,'wax',3)
    for x,drop in [(-.085,.18),(-.043,.124),(.072,.155)]:
        f.head.sinew([(x,-.105,-.044),(x+.009,-.126,-.096),
                      (x-.007,-.103,-drop)],[.023,.016,.005],'wax')
    f.right.sinew([(.037,-.021,-.021),(.089,-.047,-.079),
                   (.112,-.066,-.135)],[.029,.030,.018],'blood')
    f.right.ell((.113,-.073,-.14),(.039,.025,.034),'wax',7,4)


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
    # The ring passes through a pierced tongue. Red flexors disappear
    # between the iron knuckles as each fist curls toward the dock.
    f.head.sinew([(0,-.143,-.047),(.050,-.169,-.095),
                  (.017,-.173,-.156),(-.047,-.151,-.201)],
                 [.036,.045,.033,.008],'choir_flesh')
    for s,hand in [(1,f.left),(-1,f.right)]:
        for j in range(3):
            x=(j-1)*.052
            hand.sinew([(x*.7,-.045,.067),(x,-.118,.021),
                        (x+s*.012,-.152,-.052),(x+s*.017,-.115,-.118)],
                       [.019,.022,.017,.007],'blood')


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
    # Slanted gill covers leave three red gaps below either fin.
    for s in (-1,1):
        for j in range(3):
            z=.035-.053*j
            f.head.sinew([(s*.081,-.094,z),(s*.137,-.081,z+.014),
                          (s*.169,-.016,z-.028)],[.017,.027,.008],'choir_flesh')
            f.head.panel([(s*.09,z+.027),(s*.175,z+.041),(s*.157,z-.007)],
                         -.067,.018,'scale')
    f.right.panel([(-.080,-.139),(0,-.048),(.081,-.161),(.060,-.222),(0,-.15),
                   (-.066,-.211)],-.064,.013,'hide')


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
    # The pleats grow out of the palm. Long finger bones give each fan
    # a living leading edge, with tendon visible along the folded membrane.
    for s,hand in [(1,f.left),(-1,f.right)]:
        for j in range(3):
            x=s*(.050+.082*j); z=(.39-.052*j)*(1. if s>0 else .74)
            hand.sinew([(s*.014,-.025,.013),(x*.38,-.052,z*.42),
                        (x*.76,-.041,z*.78),(x,-.023,z)],
                       [.019,.020,.014,.005],'bone')
    f.head.sinew([(-.082,-.101,.063),(-.129,-.098,-.005),
                  (-.107,-.089,-.123),(-.046,-.068,-.18)],
                 [.023,.035,.022,.009],'choir_flesh')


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
    # Two shoulder tendons are peeled into deep arches; empty space under
    # each arch separates the bowed spine from the knuckle-bearing arm.
    for s in (-1,1):
        f.body.sinew([(s*.080,.070,.158),(s*.200,.030,.231),
                      (s*.323,-.030,.173),(s*.393,-.049,.021),
                      (s*.334,-.070,-.104)],
                     [.051,.064,.045,.036,.020],'choir_flesh')
        f.head.panel([(s*.055,-.066),(s*.17,-.04),(s*.133,-.15),(s*.070,-.20)],
                     -.119,.041,'hide')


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
    # Braided optic nerves climb the backs of the three mirror stalks,
    # leaving the interval swept by the paired return shutters clear.
    for x,z in [(-.24,.17),(.01,.34),(.225,.215)]:
        h.sinew([(x*.13,.083,-.039),(x*.48,.094,z*.28),
                 (x*.88,.065,z*.70),(x,.040,z-.014)],
                [.026,.034,.023,.014],'choir_flesh')
    for s in (-1,1):
        f.body.panel([(s*.181,.004),(s*.279,.056),(s*.244,-.132),
                      (s*.198,-.209)],.012,.027,'glass')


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
    # The offertory bowl has a soft biting lip. Its tongue supports a
    # single coin where it curls back toward the spilling rim.
    f.left.mouth((0,-.137,.018),.094,.050,.034,'choir_flesh',4)
    f.left.sinew([(.029,-.108,.004),(.092,-.146,-.050),(.119,-.101,-.117),
                  (.141,-.052,-.097)],[.024,.031,.023,.010],'blood')
    f.left.ell((.129,-.086,-.105),(.033,.014,.032),'brass',7,3)
    f.head.sinew([(-.108,-.084,.070),(-.151,-.086,-.006),(-.157,-.078,-.132),
                  (-.103,-.048,-.215)],[.030,.052,.030,.010],'choir_flesh')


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
    # A second, downward-looking mouth hangs under the marionette jaw;
    # below it the spinal cord remains suspended inside the rib basket.
    f.head.mouth((0,-.147,-.116),.069,.077,.036,'bone',5)
    f.body.sinew([(-.047,-.111,.047),(-.097,-.134,-.073),
                  (.011,-.152,-.196),(-.047,-.141,-.33)],
                 [.033,.042,.030,.011],'choir_flesh')
    for s in (-1,1):
        f.head.rod((s*.078,-.088,.009),(s*.085,-.151,-.108),.016,.009,'blood')


# Peak of the encounter tell in world rest axes, in degrees. Attack timing is
# baked by the shared exporter. Each accent follows the modeled implement.
OMENS = {
    'ink_surgeon': {'Head':(16,0,-12),'Forearm.R':(-36,12,-17),'Arm.L':(4,0,13)},
    'flue_keeper': {'Chest':(-6,-3,-9),'Forearm.L':(-24,0,12),'Head':(13,0,-16)},
    'cistern_diver': {'Chest':(10,0,-12),'Forearm.R':(-29,12,9),'Head':(-14,0,12)},
    'mortuary_bellows': {'Chest':(22,0,-8),'Head':(-20,0,8),'Arm.R':(-25,4,12)},
    'glass_lecturer': {'Arm.L':(-14,4,14),'Forearm.R':(-33,-6,3),'Head':(-12,-8,-9)},
    'vestry_porter': {'Chest':(24,9,0),'Head':(-18,-7,9),'Arm.R':(19,0,-11)},
    'choir_twin': {'Head':(-10,7,-24),'Arm.R':(-25,-5,-10),'Chest':(0,0,11)},
    'vesper_astronomer': {'Head':(-22,0,-15),'Forearm.L':(-30,18,3),'Chest':(-8,8,13)},
    'night_cartographer': {'Head':(16,2,24),'Arm.R':(-29,0,14),'Forearm.L':(-20,0,-7)},
    'tithe_weight': {'Chest':(7,-11,-6),'Arm.L':(-36,0,-16),'Arm.R':(18,0,10)},
    'latch_bailiff': {'Chest':(0,0,-13),'Arm.L':(-19,10,-18),'Forearm.L':(-23,17,-12),
                      'Arm.R':(-6,-12,-13),'Forearm.R':(-4,6,-28),'GateGuard':(0,0,-35),
                      'Head':(-5,2,13),'WardSeal':(0,0,0),'KeyBit':(0,0,0)},
    'wheel_penitent': {'Chest':(18,-9,5),'Forearm.L':(-32,-4,-7),'Arm.R':(20,10,4)},
    'urn_groom': {'Head':(0,-9,22),'Forearm.L':(-31,0,-13),'Chest':(-8,2,4)},
    'wax_arbitrator': {'Forearm.L':(29,0,15),'Head':(-11,0,13),'Forearm.R':(-18,0,4)},
    'quay_knocker': {'Chest':(13,-6,14),'Arm.R':(20,0,10),'Forearm.L':(-27,0,7)},
    'undertow_usher': {'Head':(-10,-10,8),'Arm.R':(-13,6,-22),'Forearm.L':(-36,8,2)},
    'velum_dancer': {'Arm.L':(-13,-23,23),'Arm.R':(12,21,12),'Chest':(0,-9,-15)},
    'knuckle_pilgrim': {'Chest':(-18,0,10),'Arm.L':(-19,9,-8),'Head':(-18,5,-10)},
    'mirrorgraft': {'Head':(-3,0,0),'Chest':(0,0,0),'MirrorLid.L':(0,0,79),
                    'MirrorLid.R':(0,0,-79),'ReturnIris':(0,0,0),'ChoirEye1':(0,0,12),
                    'ChoirEye2':(-7,0,0),'ChoirEye3':(0,0,-12),'Forearm.L':(-15,7,-10)},
    'scarlet_almoner': {'Forearm.L':(-21,5,-26),'Head':(17,8,12),'Chest':(5,-10,0)},
    'ossuary_surrogate': {'Head':(23,11,-10),'Arm.L':(-21,-18,1),'Forearm.R':(-35,0,15)},
}


class BodyPlan:
    """Author articulated bodies directly in floor space, facing the player at -Y."""
    def __init__(self):
        self.k = Kit()
        self.body = self.joint('Root', (0,0,0), None)

    def joint(self, name, pivot, parent='Root', cue=(0,0,0)):
        self.k.part(name, pivot, parent)
        self.k.motion[name] = cue
        return Socket(self.k, name, (0,0,0))

    def legs(self, pairs, material, radius):
        """Each triplet describes the hip, knee and planted toe on one side."""
        for index, points in enumerate(pairs):
            for sign, side in [(1,'L'),(-1,'R')]:
                hip,knee,toe = [(sign*x,y,z) for x,y,z in points]
                name = f'Leg{index}.{side}'
                upper = self.joint(name,hip)
                upper.rod(hip,knee,radius,radius*.64,material)
                lower = self.joint(f'Shin{index}.{side}',knee,name)
                lower.rod(knee,toe,radius*.68,.014,material)
                lower.ell(toe,(radius*.65,radius*.86,.025),material)

    def eye(self, socket, point, radius):
        x,y,z = point
        socket.ell(point,(radius,radius*.48,radius),'glass',8,4)
        socket.ell((x,y-radius*.45,z),(.19*radius,.10*radius,.70*radius),'iron',6,3)


def carrion_chandler(f):
    b = f.body
    b.ell((0,.07,.16),(.31,.62,.16),'hide',10)
    for x,y,z,r in [(-.10,.26,.30,.22),(.09,.04,.33,.25),(-.07,-.17,.32,.23)]:
        b.ell((x,y,z),(r,r*1.21,r),'wax')
    neck = f.joint('WickHead',(0,-.30,.25),cue=(-26,0,-8))
    neck.rod((0,-.28,.25),(0,-.47,.53),.16,.115,'wax')
    neck.ell((0,-.49,.55),(.14,.13,.13),'wax')
    f.eye(neck,(0,-.60,.56),.070)
    candles(neck,[(-.065,-.47,.61,.15),(.05,-.49,.64,.21)])
    for x,y,h in [(-.12,.18,.20),(.13,.02,.13),(.06,.31,.28)]:
        candles(b,[(x,y,.44,h)])
    # The wax skin slides off one cheek in curtains around the wick's
    # true feeding mouth. Low drain holes puncture the flank above the foot.
    neck.mouth((0,-.599,.513),.096,.073,.043,'wax',5)
    for x,drop in [(-.099,.145),(-.067,.097),(.085,.113)]:
        neck.sinew([(x,-.560,.56),(x*1.12,-.583,.50),
                    (x*.97,-.531,.51-drop)],[.025,.027,.009],'wax')
    for j in range(3):
        b.mouth((-.18+j*.128,-.243,.318-.035*(j%2)),.055,.039,.035,'hide')


def salter_of_names(f):
    b = f.body
    b.ell((0,0,.25),(.28,.33,.15),'scale',9)
    f.legs([((.16,y,.22),(.40+i*.045,y+.05,.32),(.48+i*.03,y-.04,.025))
            for i,y in enumerate([-.12,.015,.18])],'scale',.048)
    for s,side in [(1,'L'),(-1,'R')]:
        arm = f.joint('Claw.'+side,(s*.19,-.16,.24),cue=(9,12*s,30*s))
        arm.track([(s*.19,-.16,.24),(s*.35,-.29,.23),(s*.39,-.38,.34)],.063,'scale')
        for jaw in [-1,1]:
            arm.rod((s*.39,-.38,.34),(s*(.39+jaw*.08),-.50,.38),.071,.039,'bone',4)
            arm.rod((s*(.39+jaw*.08),-.50,.38),(s*(.39+jaw*.045),-.59,.40),.04,0,'glass',4)
    for x,y,h in [(-.14,.06,.19),(.05,.15,.24),(.16,-.02,.13),(0,-.09,.10)]:
        b.rod((x,y,.33),(x*1.28,y+.02,.36+h),.067,0,'ceramic',4)
    # Two salt pits sit below a pale mineral brow.
    for s in (-1,1):
        b.ell((s*.077,-.286,.30),(.048,.032,.035),'wax')
        b.ell((s*.077,-.315,.30),(.014,.011,.025),'blood')
    # Serrated porcelain plates split along the midline, framing a wet
    # mineral seam and widening the outline behind the striking claw.
    for s in (-1,1):
        b.panel([(s*.026,.35),(s*.087,.488),(s*.129,.414),
                 (s*.264,.450),(s*.246,.341),(s*.199,.288)],
                -.125,.169,'ceramic')
        b.sinew([(s*.058,-.213,.335),(s*.090,-.181,.384),
                 (s*.077,-.045,.426)],[.019,.029,.010],'choir_flesh')
    b.mouth((0,-.299,.227),.088,.038,.045,'bone',5)


def cradle_widow(f):
    b = f.body
    b.ell((0,-.15,.43),(.21,.24,.16),'hide')
    b.ell((0,.23,.57),(.28,.39,.27),'velvet',10)
    for y,z in [(.02,.62),(.27,.79),(.44,.72)]:
        b.hoop((0,y,z),.26,.17,.024,'wood',8)
    b.box((0,.22,.75),(.35,.49,.10),'parchment')
    for s in (-1,1):
        b.track([(s*.20,-.045,.66),(s*.237,.05,.76),(s*.237,.40,.79),
                 (s*.19,.51,.72)],.024,'wood')
    b.ell((0,.24,.81),(.10,.16,.065),'wax')
    f.legs([((.14,y,.42),(.57+abs(y)*.38,yy,.64+abs(y)*.36),
             (.68+abs(y)*.3,yy*1.8,.025))
            for y,yy in [(-.21,-.41),(-.09,-.15),(.05,.14),(.17,.36)]],'hide',.059)
    head = f.joint('Jaw',(0,-.26,.46),cue=(-28,0,0))
    for s in [-1,1]:
        head.track([(s*.08,-.27,.48),(s*.13,-.42,.47),(s*.10,-.47,.35)],.044,'bone',.003)
        f.eye(head,(s*.071,-.346,.50),.037)
    # The wax swaddling is split at one end by soft egg membranes.
    # Three little spinnerets sit among the widely spread chelicerae.
    for x,y,r in [(-.055,.20,.065),(.065,.285,.051),(.010,.350,.040)]:
        b.ell((x,y,.84),(r,r*1.18,r*.83),'wax',8,4)
        b.sinew([(x-.7*r,y-r*.62,.852),(x,y-r*.33,.865+r*.54),
                 (x+r*.50,y+r*.54,.861)],[.010,.013,.005],'blood',5)
    head.mouth((0,-.369,.418),.083,.058,.047,'hide',6)
    for s in (-1,1):
        head.sinew([(s*.038,-.330,.421),(s*.096,-.393,.389),
                    (s*.077,-.449,.352)],[.023,.021,.008],'choir_flesh')


def hearth_chimera(f):
    b = f.body
    b.box((0,.10,.64),(.70,.82,.57),'iron')
    b.box((0,.10,.94),(.80,.88,.072),'stone')
    b.rod((-.13,.37,.96),(-.13,.41,1.24),.10,.096,'iron',8)
    f.legs([((.28,-.16,.56),(.48,-.27,.36),(.54,-.19,.025)),
            ((.27,.36,.57),(.43,.46,.29),(.52,.57,.025))],'stone',.126)
    jaw = f.joint('FurnaceJaw',(0,-.32,.43),cue=(-34,0,0))
    jaw.box((0,-.38,.44),(.63,.28,.11),'iron')
    for i in range(5):
        x = (i-2)*.109
        jaw.rod((x,-.48,.47),(x,-.49,.59),.035,0,'steel',4)
        b.rod((x,-.33,.87),(x,-.37,.72),.041,0,'iron',4)
    b.box((0,-.319,.68),(.48,.036,.29),'blood')
    for x in (-.15,-.05,.05,.15):
        b.rod((x,-.347,.64),(x,-.347,.76),.015,.015,'iron',5)
    for y in (-.19,.33):
        b.box((0,y,.66),(.72,.048,.55),'brass')
    # Two hot lobes press through the furnace cheeks. Ribbed feed tubes
    # hang from the fixed boiler and a broad tongue rides the hinged door.
    for s in (-1,1):
        b.ell((s*.343,-.103,.665),(.096,.170,.166),'choir_flesh',9,5)
        for j in range(3):
            z=.78-j*.092
            b.sinew([(s*.341,-.229,z),(s*.426,-.169,z-.014),
                     (s*.425,-.050,z-.059),(s*.351,.015,z-.084)],
                    [.025,.030,.023,.009],'bone')
    jaw.sinew([(-.122,-.358,.496),(-.028,-.437,.503),
               (.082,-.466,.511),(.163,-.438,.502)],[.028,.045,.037,.012],'blood')


def organ_votary(f):
    b = f.body
    b.box((0,.04,.59),(.79,.43,.39),'wood')
    f.legs([((.28,-.10,.50),(.38,-.17,.29),(.36,-.26,.025)),
            ((.27,.17,.48),(.34,.30,.29),(.43,.32,.025))],'brass',.086)
    chest = f.joint('PipeBank',(0,.04,.72),cue=(-19,0,0))
    for i in range(7):
        x=(i-3)*.107
        top=.96+.36*(1-abs(i-2)/5)
        chest.rod((x,.07,.66),(x,.07,top),.058,.058,'brass',8)
        chest.rod((x,.07,top-.05),(x,-.048,top+.015),.057,.073,'brass',8)
        chest.ell((x,-.092,top+.019),(.050,.015,.040),'iron')
    for i in range(9):
        b.box(((i-4)*.067,-.21,.56),(.058,.12,.044),'bone')
    b.ell((0,-.185,.68),(.091,.025,.063),'brass')
    b.rod((-.039,-.214,.651),(.042,-.214,.704),.009,.007,'blood',5)
    # Vocal cords span the larger pipe openings. The bellows muscle is
    # hung in a low sling, visible in the interval between the front legs.
    for i in range(1,6):
        x=(i-3)*.107; top=.96+.36*(1-abs(i-2)/5)
        chest.mouth((x,-.087,top+.020),.046,.038,.024,'choir_flesh')
        chest.sinew([(x-.022,-.104,top+.003),(x-.006,-.110,top+.022),
                     (x+.022,-.102,top+.038)],[.006,.009,.004],'wax',5)
    b.ell((0,-.120,.393),(.225,.110,.091),'choir_flesh',9,4)
    for s in (-1,1):
        b.sinew([(s*.28,-.13,.511),(s*.204,-.179,.392),
                 (s*.088,-.146,.344)],[.024,.037,.013],'brass')


def tide_chorister(f):
    b = f.body
    b.ell((-.10,.19,.15),(.34,.53,.15),'scale')
    b.track([(-.05,.45,.15),(.26,.58,.14),(.47,.40,.13),(.53,.26,.17)],.10,'scale',.018)
    b.rod((-.13,.04,.16),(0,-.08,.57),.22,.16,'scale',9)
    throat = f.joint('Throat',(0,-.08,.57),cue=(-31,0,7))
    throat.rod((0,-.08,.55),(0,-.20,.83),.15,.21,'blood',9)
    for i in range(7):
        angle=(i+0.5)*pi/7
        end=(.42*cos(angle),-.25,.81+.39*sin(angle))
        start=(end[0]*.22,-.17,.76)
        throat.rod(start,end,.048,.082,'bone',7)
        throat.ell((end[0],end[1]-.025,end[2]),(.055,.031,.060),'blood')
    throat.ell((0,-.368,.81),(.120,.035,.071),'hide')
    throat.ell((0,-.401,.81),(.074,.016,.042),'iron')
    # Seven wet, asymmetric bells share one larynx. Each horn now ends
    # in a hollow, rolled lip instead of a flat stop.
    for i in range(7):
        angle=(i+.5)*pi/7
        x=.42*cos(angle); z=.81+.39*sin(angle)
        throat.mouth((x,-.280,z),.065,.062,.041,'choir_flesh')
    for s in (-1,1):
        throat.sinew([(s*.040,-.204,.57),(s*.146,-.259,.700),
                      (s*.223,-.247,.836),(s*.272,-.216,.924)],
                     [.030,.042,.027,.010],'scale')


def thorn_abbess(f):
    b = f.body
    b.rod((0,0,.45),(-.10,.06,1.31),.24,.16,'wood',8)
    b.rod((-.10,.06,1.27),(.09,0,1.99),.16,.09,'wood',7)
    for i in range(5):
        a=i*2*pi/5
        top=(.11*cos(a),.11*sin(a),.56)
        bend=(.38*cos(a),.38*sin(a),.25)
        toe=(.54*cos(a),.54*sin(a),.031)
        leg=f.joint('RootLeg'+str(i),top)
        leg.rod(top,bend,.13,.078,'wood')
        leg.rod(bend,toe,.079,.012,'wood')
    for i,(s,z,reach) in enumerate([(-1,1.07,.58),(1,1.30,.75),(-1,1.59,.69),(1,1.84,.46)]):
        p=(0,.02,z)
        arm=f.joint('BoughArm'+str(i),p,cue=(-16,24*s,7*s))
        elbow=(s*.31,.04,z+.15)
        tip=(s*reach,-.09,z+.40)
        arm.rod(p,elbow,.10,.073,'wood')
        arm.rod(elbow,tip,.077,.04,'wood')
        arm.rod(elbow,(elbow[0]-.06*s,.05,elbow[2]+.21),.042,0,'wood')
        arm.panel([(tip[0],tip[2]-.03),(tip[0]+s*.11,tip[2]+.19),
                   (tip[0]+s*.04,tip[2]+.16),(tip[0]-s*.12,tip[2]+.06)],-.125,.053,'bone')
    b.ell((.067,-.048,1.88),(.13,.08,.19),'velvet')
    b.panel([(-.028,1.95),(.15,1.94),(.08,1.76)],-.13,.035,'bone')
    b.ell((.060,-.141,1.895),(.022,.012,.050),'blood')
    # The trunk has grown around the face as two cheeks of pale bark.
    # Its exposed larynx descends beneath them in a long thorned cord.
    for s in (-1,1):
        b.sinew([(.059+s*.030,-.097,2.005),(.064+s*.128,-.102,1.946),
                 (.066+s*.143,-.118,1.843),(.058+s*.070,-.116,1.734)],
                [.024,.053,.037,.012],'bone')
    b.sinew([(.060,-.115,1.758),(.005,-.114,1.650),
             (-.076,-.089,1.563),(-.091,-.048,1.438)],
            [.028,.058,.036,.012],'choir_flesh')
    for s in (-1,1):
        b.rod((.013,-.101,1.65),(.013+s*.078,-.126,1.717),.022,.002,'wood',5)


def marrow_notary(f):
    b=f.body
    b.box((0,.035,.11),(.73,.70,.12),'leather')
    for s in [-1,1]:
        b.box((s*.19,.03,.19),(.32,.63,.11),'parchment')
        b.rod((s*.28,-.27,.071),(s*.28,.30,.071),.070,.070,'wood',9)
    b.ell((-.08,.16,.40),(.26,.26,.26),'bone',9)
    b.hoop((-.08,-.043,.41),.16,.16,.027,'brass')
    b.ell((-.08,-.081,.41),(.108,.030,.097),'blood',7,4)
    b.rod((-.12,-.113,.385),(-.049,-.113,.448),.014,.014,'wax',4)
    arm=f.joint('QuillArm',(.12,.11,.47),cue=(-26,7,21))
    arm.track([(.12,.11,.47),(.35,.10,.56),(.39,-.15,.48)],.064,'bone')
    arm.panel([(.39,.40),(.40,.74),(.62,1.02),(.63,.79),(.48,.56)],-.18,.050,'parchment')
    arm.rod((.40,-.16,.62),(.37,-.17,.23),.021,0,'iron',5)
    # A bifid tongue doubles as a blotter beneath the skull seal. The
    # quill grows from two long bones split apart around its bloody nib.
    b.sinew([(-.082,-.061,.351),(-.119,-.109,.298),
             (-.071,-.166,.257),(.001,-.192,.258)],
            [.032,.041,.028,.012],'choir_flesh')
    for s in (-1,1):
        arm.sinew([(.375,-.121,.470),(.410+s*.046,-.171,.557),
                   (.452+s*.056,-.181,.681),(.492+s*.029,-.173,.756)],
                  [.025,.029,.019,.009],'bone')
    arm.ell((.476,-.17,.688),(.041,.027,.074),'blood',7,4)


def pulpit_runner(f):
    b=f.body
    b.rod((0,0,0),(0,0,.26),.067,.050,'iron')
    b.rod((0,0,.24),(.04,.06,1.04),.051,.083,'wood')
    for i in range(4):
        b.rod((.005*i,.01*i,.32+i*.12),(.005*i,.01*i,.36+i*.12),.071,.071,'brass')
    deck=f.joint('Lectern',(0,.052,1.0),cue=(-14,0,-18))
    deck.panel([(-.27,.99),(.26,.99),(.35,1.31),(-.31,1.44)],-.16,.34,'wood')
    deck.box((0,-.09,1.41),(.72,.45,.065),'parchment')
    for x in (-.085,0,.085):
        deck.rod((x,-.176,1.15),(x,-.176,1.29-abs(x)*.52),.024,.017,'brass',5)
    arm=f.joint('LanceArm',(.24,0,1.16),'Lectern',(-34,-12,8))
    arm.track([(.24,0,1.16),(.41,.02,1.10),(.48,-.14,1.30)],.050,'iron')
    arm.rod((.40,.25,1.07),(.55,-.55,1.68),.027,.028,'brass')
    arm.rod((.55,-.55,1.68),(.60,-.79,1.85),.056,0,'bone',4)
    # The lectern split along the grain into a preaching mouth. A
    # shrivelled Achilles tendon winds the length of the single stilt.
    deck.mouth((0,-.177,1.248),.125,.081,.051,'hide',6)
    b.sinew([(-.046,.017,.238),(-.092,.039,.434),(-.016,.090,.624),
             (.081,.073,.830),(.050,.032,.963)],[.021,.032,.046,.035,.014],'choir_flesh')
    for x in [-.141,.141]:
        deck.rod((x,-.147,1.195),(x*1.37,-.133,1.098),.025,.005,'bone')


def shutter_saint(f):
    b=f.body
    b.panel([(-.26,0),(.26,0),(.21,.21),(.10,.32),(-.10,.32),(-.21,.21)],-.15,.32,'stone')
    b.rod((0,0,.18),(0,0,.58),.10,.16,'wood')
    b.panel([(-.18,.40),(.18,.40),(.19,1.14),(0,1.40),(-.19,1.14)],-.06,.16,'wood')
    f.eye(b,(0,-.072,.91),.131)
    for s,side in [(1,'L'),(-1,'R')]:
        door=f.joint('Shutter.'+side,(s*.18,-.02,.74),cue=(0,0,s*53))
        door.panel([(s*.17,.42),(s*.51,.53),(s*.62,1.12),(s*.43,1.36),(s*.17,1.16)],-.07,.089,'wood')
        for i in range(3):
            z=.62+i*.15
            door.rod((s*.21,-.09,z),(s*.49,-.09,z+.07),.021,.028,'brass')
        door.rod((s*.45,-.09,.71),(s*.59,-.14,.52),.064,0,'bone',4)
    # The lids of the triptych expose a soft capsule around the eye.
    # Ligaments follow the opening doors and stay outside its sightline.
    for s,side in [(1,'L'),(-1,'R')]:
        lid=Socket(f.k,'Shutter.'+side,(0,0,0))
        lid.sinew([(s*.185,-.062,.531),(s*.268,-.119,.687),
                   (s*.292,-.117,.920),(s*.436,-.110,1.192)],
                  [.033,.053,.031,.011],'choir_flesh')
        b.sinew([(s*.042,-.085,1.085),(s*.117,-.096,1.027),
                 (s*.145,-.094,.921),(s*.103,-.099,.835)],
                [.017,.025,.020,.007],'wax')


def last_archivist(f):
    b=f.body
    for s in [-1,1]:
        for y in [-.19,.24]:
            b.rod((s*.30,y,.154),(s*.39,y,.154),.154,.154,'iron',12)
            b.rod((s*.38,y,.154),(s*.406,y,.154),.06,.06,'brass',8)
    b.box((0,.03,.33),(.69,.72,.14),'wood')
    for i in range(3):
        b.box((.014*(i%2),.04,.43+.07*i),(.48-.04*i,.45,.060),'parchment')
    for s in [-1,1]:
        b.rod((s*.29,.16,.37),(s*.29,.16,.99),.049,.047,'iron')
    b.box((0,.16,.98),(.67,.14,.09),'wood')
    piston=f.joint('PressJaw',(0,.15,.93),cue=(28,0,0))
    piston.rod((0,.15,.95),(0,-.035,.72),.06,.071,'brass')
    piston.box((0,-.035,.70),(.47,.39,.075),'iron')
    piston.box((0,-.242,.70),(.165,.036,.055),'blood')
    arm=f.joint('IndexArm',(-.29,.13,.73),cue=(0,-15,-29))
    arm.track([(-.29,.13,.73),(-.49,-.07,.76),(-.50,-.33,.70)],.042,'brass')
    for s in [-1,1]:
        arm.track([(-.50,-.33,.70),(-.50+s*.065,-.41,.68),(-.50+s*.040,-.46,.61)],.026,'bone',.004)
    # The platen is fitted with worn molars. A strip of tongue is
    # pressed between the signatures beneath the mobile jaw.
    for i in range(5):
        x=(i-2)*.083
        piston.ell((x,-.200,.658),(.041,.040,.036),'bone',7,4)
        piston.ell((x+.006,-.195,.636),(.021,.025,.029),'wax',6,3)
    b.sinew([(-.125,-.132,.552),(-.074,-.196,.572),(.030,-.240,.556),
             (.121,-.267,.521),(.155,-.253,.484)],[.027,.046,.043,.026,.010],'choir_flesh')
    arm.sinew([(-.303,.104,.734),(-.422,.025,.788),(-.505,-.094,.748),
               (-.490,-.238,.710)],[.027,.039,.024,.010],'blood')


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


UNUSUAL = {
    'carrion_chandler', 'salter_of_names', 'cradle_widow', 'hearth_chimera',
    'organ_votary', 'tide_chorister', 'thorn_abbess', 'marrow_notary',
    'pulpit_runner', 'shutter_saint', 'last_archivist',
}


# Whole-body art direction in metres. A change here moves the skin and every pivot.
SIZE = {
    'ink_surgeon':(.91,.99,.84), 'flue_keeper':(.85,.91,1.18),
    'cistern_diver':(1.35,1.19,.77), 'mortuary_bellows':(1.25,1.17,.88),
    'glass_lecturer':(.84,.90,1.16), 'vestry_porter':(1.20,1.16,1.12),
    'choir_twin':(.90,.91,.80), 'vesper_astronomer':(.88,.90,1.11),
    'night_cartographer':(.82,.84,.72), 'tithe_weight':(1.35,1.22,1.15),
    'wheel_penitent':(1.13,1.05,.84), 'urn_groom':(.80,.78,.65),
    'wax_arbitrator':(1.19,1.13,.93), 'quay_knocker':(1.26,1.25,.90),
    'undertow_usher':(.92,.93,1.13), 'velum_dancer':(1.09,1.04,1.15),
    'knuckle_pilgrim':(1.36,1.21,.84), 'scarlet_almoner':(.90,.84,.81),
    'ossuary_surrogate':(.82,.87,1.22),
}


def additional_arms(f, asset_id):
    # A second set of limbs has distinct socket heights and consumes the free
    # space outside the primary shoulders. Each cutter can telegraph on its own.
    sternum = f.body.origin
    for sign,side in [(1,'L'),(-1,'R')]:
        start = translated(sternum,(sign*.135,.046,-.26))
        elbow = translated(start,(sign*.245,.09,-.06))
        wrist = translated(elbow,(sign*.16,-.14,.17 if sign>0 else -.13))
        joint = f.joint('AuxArm.'+side,start,'Chest')
        f.k.limb(start,elbow,.046,.032,'bone')
        name = 'AuxForearm.'+side
        grip = f.joint(name,elbow,joint.part,wrist)
        f.k.limb(elbow,wrist,.037,.026,'iron')
        if asset_id=='ink_surgeon':
            grip.rod((0,0,-.03),(sign*.085,-.11,.19),.030,.009,'steel',5)
            grip.ell((sign*.085,-.11,.19),(.032,.023,.044),'brass')
        else:
            grip.panel([(0,-.07),(sign*.11,.08),(sign*.12,.31),
                        (sign*.04,.21)],-.023,.041,'bone')
        f.k.motion[name]=(-27,sign*24,sign*4)


def body_motion(f, asset_id):
    # The baker's local Y axis is vertical. Leave the planted side level and
    # lift the opposite leg from its hip as that foot swings forward.
    def pose(clip,phase,name):
        wave=sin(2*pi*phase)
        offset=(0,0,0)
        cue=f.k.motion[name]
        if clip=='omen':
            attack=min(phase/.625,(1-phase)/.375)
            beat=attack*attack*(3-2*attack)
            angles=(cue[0]*beat,cue[2]*beat,-cue[1]*beat)
        elif name=='Root':
            angles=(0,0,0)
            if asset_id=='pulpit_runner' and clip=='advance':
                offset=(0,.15*wave**2,0)
        elif name.startswith(('Leg','RootLeg')) and clip=='advance':
            index=int(''.join(ch for ch in name if ch.isdigit()))
            side=-1 if name.endswith('.R') else 1
            if name.startswith('RootLeg'):
                # Roots fan around the trunk; swing tangentially on the floor.
                angles=(0,9*wave*(-1)**index,0)
            else:
                stride=wave*side*(-1)**index
                angles=(0,10*stride,side*11*max(0,stride))
        else:
            amplitude=.06 if clip=='idle' else .14
            angles=(cue[0]*amplitude*wave,cue[2]*amplitude*wave,-cue[1]*amplitude*wave)
        return angles,offset
    return pose


# Centreline, thickness and surface of the loaded tissue at each striking
# apparatus. Muscle bellies attach inside the mechanism at both endpoints.
ORGAN_INSERTIONS = {
    'carrion_chandler': ('WickHead', [(-.07,-.32,.29),(-.145,-.39,.36),(-.135,-.47,.49),(-.077,-.51,.57)], [.037,.080,.059,.027], 'wax'),
    'salter_of_names': ('Claw.L', [(.20,-.15,.26),(.28,-.25,.31),(.38,-.32,.34),(.41,-.39,.35)], [.026,.071,.060,.021], 'shell_inner'),
    'cradle_widow': ('Jaw', [(-.08,-.27,.48),(-.145,-.35,.52),(-.147,-.41,.45),(-.102,-.452,.38)], [.023,.054,.037,.012], 'choir_flesh'),
    'hearth_chimera': ('FurnaceJaw', [(-.25,-.31,.445),(-.21,-.439,.410),(-.09,-.481,.393),(.04,-.453,.436)], [.029,.069,.052,.029], 'choir_flesh'),
    'organ_votary': ('PipeBank', [(-.31,.09,.70),(-.21,.144,.84),(.06,.140,.92),(.20,.086,1.03)], [.054,.091,.082,.038], 'hide'),
    'tide_chorister': ('Throat', [(-.083,-.151,.63),(-.188,-.22,.78),(-.246,-.22,.94),(-.28,-.24,1.07)], [.044,.084,.063,.026], 'shell_inner'),
    'thorn_abbess': ('BoughArm2', [(-.08,.026,1.62),(-.26,-.024,1.68),(-.40,-.033,1.81),(-.60,-.073,1.94)], [.042,.077,.056,.022], 'shell_inner'),
    'marrow_notary': ('QuillArm',[(.12,.105,.47),(.22,.015,.51),(.335,-.012,.53),(.38,-.113,.49)], [.034,.076,.052,.020], 'choir_flesh'),
    'pulpit_runner': ('LanceArm',[(.27,.011,1.16),(.36,-.017,1.09),(.442,-.086,1.17),(.478,-.145,1.29)], [.027,.058,.044,.023], 'choir_flesh'),
    'shutter_saint': ('Shutter.R',[(-.18,-.037,.592),(-.29,-.103,.568),(-.40,-.112,.636),(-.48,-.083,.682)], [.023,.064,.040,.020], 'wax'),
    'last_archivist': ('PressJaw',[(-.04,.14,.91),(-.105,.097,.83),(-.144,-.005,.77),(-.138,-.087,.719)], [.028,.057,.041,.022], 'hide'),
}


def build(asset_id):
    if asset_id in UNUSUAL:
        figure = BodyPlan()
        _RECIPES[asset_id](figure)
        joint,points,radii,tile=ORGAN_INSERTIONS[asset_id]
        insertion=Socket(figure.k,joint,(0,0,0))
        insertion.sinew(points,radii,tile,8)
        figure.k.pose = body_motion(figure,asset_id)
    else:
        figure = Figure(asset_id)
        _RECIPES[asset_id](figure)
        figure.k.motion.update(OMENS[asset_id])
        if asset_id in ('ink_surgeon','ossuary_surrogate'):
            additional_arms(figure,asset_id)
    k = figure.k
    if asset_id in SIZE or asset_id in UNUSUAL:
        scale = SIZE.get(asset_id,(1.,1.,1.))
        floor = min(p[2] for p in k.verts)
        def resize(p):
            return (p[0]*scale[0],p[1]*scale[1],(p[2]-floor)*scale[2])
        k.verts = [resize(p) for p in k.verts]
        k.parts = {name:(resize(p),parent) for name,(p,parent) in k.parts.items()}
    return k
