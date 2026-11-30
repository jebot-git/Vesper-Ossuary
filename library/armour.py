"""Original wearable shells. Authoring axes are Blender X/right, Y/front, Z/up."""
from math import cos, pi, sin, tau
import json
from pathlib import Path
from .kit import Kit, cross, unit
from .armour_sets import SETS
from .equipment_selection import ARMOUR

ROOT=Path(__file__).resolve().parents[1]


def joints(slot):
    base={'Root':(None,(0.,0.,0.))}
    if slot=='arms':
        table=json.loads((ROOT/'player/rig.json').read_text())['joints']
        for side in ('L','R'):
            for name in ('UpperArm','Forearm','Wrist','Palm'):
                key=name+'.'+side
                j=table[key]
                base[key]=(j['parent'],tuple(j['position']))
    elif slot=='head':
        base['Head']=('Root',(0,1.53,0))
    elif slot=='body':
        base['Chest']=('Root',(0,1.12,0))
    else:
        base['Pelvis']=('Root',(0,.92,0))
        for side,s in [('L',-1),('R',1)]:
            base['Thigh.'+side]=('Pelvis',(s*.099,.89,0))
            base['Shin.'+side]=('Thigh.'+side,(s*.105,.49,-.012))
            base['Foot.'+side]=('Shin.'+side,(s*.11,.09,0))
    return base


def blender(xyz):
    x,y,z=xyz
    return x,-z,y


def add(a,b):
    return tuple(x+y for x,y in zip(a,b))


def mix(a,b,t):
    return tuple(x+(y-x)*t for x,y in zip(a,b))


def tube(k,a,b,r0,r1,mat,sides=8):
    k.limb(a,b,r0,r1,mat,sides)


def loft(k,rings,mat,n=10,origin=(0,0),close=False):
    """Polygonal cloth/plate shell. Radii are elliptical and the rims are open."""
    vertices=[]
    for z,w,d in rings:
        for i in range(n):
            angle=tau*(i+.5)/n
            vertices.append((origin[0]+w*sin(angle),origin[1]+d*cos(angle),z))
    faces=[]; uvs=[]
    for j in range(len(rings)-1):
        for i in range(n):
            h=(i+1)%n; a=j*n; b=a+n
            faces.append([a+i,b+i,b+h,a+h])
            uvs.append([(i/n,j/(len(rings)-1)),(i/n,(j+1)/(len(rings)-1)),
                        ((i+1)/n,(j+1)/(len(rings)-1)),((i+1)/n,j/(len(rings)-1))])
    k.add(vertices,faces,mat,uvs)
    if close:
        from .kit import planar
        ring=vertices[-n:][::-1]
        k.add(ring,[list(range(n))],mat,[planar(ring)])


def tag(k,x,y,z,w,h,mat,shape='shield'):
    contours={
        'shield':[(-.5,.42),(.5,.42),(.42,-.15),(0,-.55),(-.42,-.15)],
        'leaf':[(0,.62),(.46,.12),(.29,-.24),(0,-.55),(-.29,-.24),(-.46,.12)],
        'bar':[(-.5,.5),(.5,.37),(.5,-.5),(-.5,-.37)],
        'point':[(-.5,.5),(.5,.5),(0,-.55)],
        'arch':[(-.48,-.48),(.48,-.48),(.48,.2),(0,.55),(-.48,.2)],
    }
    k.plate([(x+a*w,z+b*h) for a,b in contours[shape]],y,.009,mat)


def glyph(k,kind,x,y,z,size,mat):
    # Each motif is drawn in antique appliqué on the front of its garment.
    paths={
      'flame': [[(-.25,-.25),(0,-.42),(.28,-.15),(.05,.52),(-.05,.06),(-.25,-.25)]],
      'page': [[(-.45,.3),(-.04,.17),(.45,.3),(.43,-.28),(0,-.41),(-.43,-.28),(-.45,.3)],[(0,.16),(0,-.39)]],
      'moth': [[(-.48,.36),(0,.02),(.48,.36),(.32,-.31),(0,-.16),(-.32,-.31),(-.48,.36)],[(0,.22),(0,-.4)]],
      'bell': [[(-.40,-.24),(-.24,.06),(-.21,.32),(.19,.32),(.25,.05),(.42,-.24),(-.40,-.24)],[(0,-.26),(0,-.44)]],
      'moon': [[(.25,.43),(-.18,.38),(-.4,.05),(-.24,-.30),(.12,-.42),(.36,-.27),(.00,-.15),(-.11,.13),(.25,.43)]],
      'vial': [[(-.13,.4),(.13,.4),(.13,.16),(.34,-.27),(.21,-.42),(-.2,-.42),(-.34,-.27),(-.13,.16),(-.13,.4)]],
      'tear': [[(0,.51),(.29,-.1),(.18,-.35),(0,-.43),(-.23,-.31),(-.28,-.1),(0,.51)]],
      'stitch': [[(-.42,-.3),(.42,.3)],[(-.27,.08),(-.11,-.19)],[(-.03,.22),(.13,-.06)],[(.17,.36),(.33,.10)]],
      'quill': [[(-.34,-.4),(.35,.43),(.17,-.03),(-.1,-.18)],[(-.13,-.15),(-.15,.1),(.16,.38)]],
      'reed': [[(-.37,-.3),(-.37,.25)],[(-.13,-.3),(-.13,.46)],[(.11,-.3),(.11,.31)],[(.35,-.3),(.35,.14)],[(-.4,-.13),(.39,-.13)]],
      'key': [[(0,-.45),(0,.13),(-.23,.29),(0,.48),(.23,.29),(0,.13)],[(0,-.27),(.27,-.27),(.27,-.4)]],
      'wheel': [[(0,.44),(.38,.22),(.38,-.22),(0,-.44),(-.38,-.22),(-.38,.22),(0,.44)],[(0,.44),(0,-.44)],[(-.38,.22),(.38,-.22)]],
      'fork': [[(0,-.47),(0,.01),(-.28,.23),(-.28,.47)],[(0,.01),(.28,.23),(.28,.47)]],
      'eye': [[(-.48,0),(-.14,.24),(.14,.24),(.48,0),(.14,-.24),(-.14,-.24),(-.48,0)],[(0,.18),(0,-.18)]],
      'coin': [[(0,.44),(.35,.25),(.4,-.16),(.09,-.4),(-.29,-.26),(-.4,.14),(0,.44)],[(-.1,.22),(.13,.22),(0,-.26)]],
      'thorn': [[(-.34,-.4),(.35,.4)],[(-.08,-.08),(-.35,.08)],[(.12,.15),(.40,.13)]],
      'arch': [[(-.4,-.4),(-.4,.09),(0,.45),(.4,.09),(.4,-.4)],[(-.17,-.4),(-.17,-.01),(0,.14),(.17,-.01),(.17,-.4)]],
      'smoke': [[(-.32,-.42),(.14,-.2),(.22,.03),(-.13,.22),(.1,.46)],[(.08,-.37),(.4,-.19)]],
      'spindle': [[(0,-.48),(0,.48)], [(-.34,.16),(0,.36),(.34,.16),(-.34,-.15),(0,-.34),(.34,-.15),(-.34,.16)]],
      'horn': [[(-.41,.42),(-.34,-.14),(0,-.39),(.34,-.14),(.41,.42),(.21,.03),(0,-.1),(-.21,.03),(-.41,.42)]],
      'scarab': [[(0,.4),(.30,.15),(.37,-.16),(0,-.4),(-.37,-.16),(-.30,.15),(0,.4)],[(0,.28),(0,-.27)],[(-.41,.04),(.41,.04)]],
    }
    for path in paths[kind]:
        for a,b in zip(path,path[1:]):
            tube(k,(x+a[0]*size,y,z+a[1]*size),(x+b[0]*size,y,z+b[1]*size),
                 size*.043,size*.043,mat,4)


def head(k,d):
    k.use('Head')
    h=d.head; m=d.shell; t=d.hardware; l=d.lining
    # Neck seal bridges independently attachable helms and cuirasses.
    loft(k,[(1.475,.084,.081),(1.542,.072,.073),(1.617,.083,.089)],l)
    # The foundation below the eyes makes a cowl, cheek guard or rising collar.
    if h in ('veil','wimple','hood','wrap','beak','rook','falcon','moth','psalter','mitre'):
        loft(k,[(1.48,.158,.116),(1.55,.132,.113),(1.66,.108,.104),(1.76,.095,.10),(1.82,.012,.025)],l,10,close=True)
    else:
        loft(k,[(1.586,.109,.100),(1.68,.120,.13),(1.76,.107,.118),(1.8,.052,.060)],m,10,close=True)
    # The generic lenses sit high, above the differing lower face silhouettes.
    for s in (-1,1):
        k.ell((s*.044,.108,1.684),(.043,.023,.020),l,6,3)
        tube(k,(s*.012,.121,1.7),(s*.089,.096,1.713),.010,.008,t,5)
    if h in ('wick','pipes','spindle','thistle','crown','key'):
        count={'wick':3,'pipes':5,'spindle':1,'thistle':9,'crown':7,'key':1}[h]
        for i in range(count):
            a=tau*i/count
            r=.074 if count>1 else 0; x=r*sin(a); y=r*cos(a)
            tip=1.91+.038*cos(2*a)
            tube(k,(x,y,1.753),(x*1.38,y*1.38,tip),.026,.019 if h in ('wick','pipes','key') else .002,m if h in ('wick','pipes') else t,6)
            if h=='wick': k.ell((x*1.38,y*1.38,tip+.021),(.013,.013,.032),'blood',6,3)
        if h=='key': k.torus((0,0,1.965),.044,.012,t,8,4)
    elif h in ('moth','crescent','fork','ox','scarab','lunar','rook','falcon'):
        angles={'moth':(.23,.12),'crescent':(.145,.2),'fork':(.10,.22),'ox':(.24,.055),
                'scarab':(.16,.06),'lunar':(.155,.18),'rook':(.21,.095),'falcon':(.18,.075)}
        w,rise=angles[h]
        for s in (-1,1):
            x=s*.084
            if h in ('moth','rook','falcon','scarab'):
                k.plate([(x,1.68),(s*w,1.75+rise),(s*(w-.024),1.70+rise*.40),(s*.113,1.647)],-.025,.037,m)
                tube(k,(x,.013,1.70),(s*(w-.015),.013,1.74+rise),.011,.004,t)
            else:
                bend=(s*w,0,1.76+rise*.25); peak=(s*(w-.031),.013,1.77+rise)
                tube(k,(x,0,1.71),bend,.039,.023,t);tube(k,bend,peak,.023,.001,t)
        if h in ('rook','falcon'): tube(k,(0,.106,1.682),(0,.201,1.638),.044,.004,t,4)
    elif h in ('veil','wimple','hood','wrap','psalter'):
        length={'veil':.188,'wimple':.12,'hood':.10,'wrap':.07,'psalter':.152}[h]
        for s in (-1,1):
            tag(k,s*.073,.098,1.62-length*.2,.101,length,m,'point' if h!='wrap' else 'bar')
        tag(k,0,.122,1.636,.135,.054,l,'bar')
        if h=='psalter':
            for s in (-1,1): tag(k,s*.044,.028,1.806,.073,.095,t,'bar')
        if h=='wimple': loft(k,[(1.75,.116,.13),(1.79,.105,.115)],m)
    elif h in ('bell','censer','brim','hoop','tower','gate','lantern','lamp'):
        width={'bell':.153,'censer':.132,'brim':.217,'hoop':.133,'tower':.122,'gate':.137,'lantern':.155,'lamp':.126}[h]
        loft(k,[(1.726,width,.91*width),(1.754,.111,.10),(1.83,.078,.075)],m,8 if h not in ('gate','tower') else 4,close=True)
        if h in ('lantern','lamp','gate','tower','censer'):
            for i in range(-2,3):
                x=.042*i
                tube(k,(x,.097,1.735),(x*.88,.114,1.61 if h in ('tower','gate') else 1.64),.007,.009,t,5)
        else:
            loft(k,[(1.725,width+.002,width*.91),(1.74,width+.002,width*.91)],t)
        if h=='tower':
            for s in (-1,1): k.box((s*.059,0,1.845),(.04,.11,.046),t)
    elif h in ('mitre','goggle','scale','beak','mirror'):
        if h=='mitre': tag(k,0,.059,1.797,.21,.25,m,'arch')
        if h=='goggle':
            for s in (-1,1): k.ell((s*.052,.129,1.674),(.045,.035,.043),'glass',8,4)
        if h=='scale':
            for s in (-1,1): tag(k,s*.079,.094,1.625,.075,.135,t,'shield')
        if h=='beak': tube(k,(0,.107,1.664),(0,.263,1.58),.058,.005,m,6)
        if h=='mirror': k.ell((0,.115,1.668),(.099,.035,.093),'glass',8,4)
    if h not in ('mirror','wrap','brim','goggle','veil','wimple','beak'):
        tag(k,0,.124,1.625,.092,.089,m,'leaf')


def body(k,d,slug=None):
    k.use('Chest')
    cut=d.body; m=d.shell;l=d.lining;t=d.hardware
    width={'cloth':.188,'leather':.196,'mail':.205,'plate':.216}[d.weight_class]
    depth={'cloth':.137,'leather':.145,'mail':.149,'plate':.158}[d.weight_class]
    bottom={'surplice':.77,'stole':.87,'wings':.935,'bellcoat':.81,'cope':.76,'apron':.94,
            'mantle':.87,'folio':.91,'shortcoat':.94,'pouch':.86,'capstan':.93,'barrel':.90,
            'scales':.84,'collar':.90,'shrine':.92,'cuirass':.86,'plaque':.91}[cut]
    flair=width*(1.24 if cut in ('surplice','cope','bellcoat','mantle') else 1.)
    loft(k,[(bottom,flair,depth*1.08),(1.035,.153,depth*.81),(1.15,.154,depth*.87),
            (1.32,width,depth),(1.435,width*.94,depth*.83),(1.5,.093,.085)],m,12)
    loft(k,[(1.039,.157,depth*.85),(1.084,.155,depth*.84)],t)
    if cut in ('surplice','stole','mantle','cope','wings'):
        for s in (-1,1):
            x=s*width*.6
            if cut in ('mantle','cope','wings'):
                k.plate([(s*.067,1.475),(s*width,1.453),(s*(width+.069),1.24),(s*(width+.022),1.24-(.20 if cut=='wings' else .055)),(s*.092,1.31)],.086,.026,l)
            if cut in ('stole','surplice','cope'):
                k.plate([(s*.061,1.46),(s*.120,1.434),(s*.113,bottom-.06),(s*.065,bottom-.08)],depth*.92,.01,l)
            if cut=='wings':
                for i in range(3):tag(k,s*(.138+.024*i),.128,1.26-.035*i,.051,.16,t,'point')
    elif cut in ('scales','cuirass','plaque','barrel'):
        for i in range(3):
            ratio=1-.10*i; z=1.31-.088*i
            tag(k,0,depth-.008-.009*i,z,width*1.64*ratio,.129,l if i==1 else m,'shield' if cut!='barrel' else 'bar')
        if cut in ('cuirass','barrel'):
            for z,w,dd in [(1.23,.187,depth*.98),(1.39,width*.99,depth*.95)]:
                loft(k,[(z,w,dd),(z+.021,w+.002,dd+.002)],t,12)
    elif cut in ('folio','apron','shrine'):
        tag(k,0,depth*.97,1.18,.23 if cut!='folio' else .28,.46,l,'arch' if cut=='shrine' else 'bar')
        if cut=='folio':
            k.box((0,depth+.012,1.18),(.018,.015,.42),t)
        if cut=='apron':
            for s in (-1,1): tube(k,(s*.076,depth*.91,1.39),(s*.12,.086,1.448),.018,.017,l)
        if cut=='shrine':
            for s in (-1,1):
                tube(k,(s*.096,depth+.014,1.01),(s*.096,depth+.014,1.33),.013,.013,t)
                tube(k,(s*.096,depth+.014,1.33),(0,depth+.015,1.427),.014,.011,t)
    elif cut in ('shortcoat','pouch','capstan','collar','bellcoat'):
        for s in (-1,1):
            if cut in ('shortcoat','pouch') and slug not in ARMOUR:
                k.box((s*.13,.12,1.07),(.075,.064,.104),l)
                tag(k,s*.13,.151,1.081,.074,.064,t,'point')
            if cut in ('collar','bellcoat'):
                tag(k,s*.122,.096,1.40,.159,.17,t,'leaf' if cut=='collar' else 'point')
            if cut=='capstan':
                tube(k,(s*.13,.108,1.1),(-s*.125,.112,1.392),.017,.017,l,5)
    if d.weight_class=='cloth' and cut in ('surplice','cope','stole','folio','mantle'):
        # The choir's long hanging panels have a separate, open leg silhouette.
        for side in (-1,1):
            k.plate([(side*.036,.99),(side*.139,.99),(side*.174,.50),(side*.075,.56)],
                    .104,.014,l if side<0 else m)
    if d.weight_class=='plate':
        for side in (-1,1):
            for v in range(3):
                z=.97-v*.069
                tag(k,side*(.106+.016*v),.132-.008*v,z,.157,.13,m if v!=1 else t,'shield')
    # Two physical storage pouches correspond to the two torso inventory slots.
    # They sit below the belt on opposite sides and remain part of the Chest
    # shell, so independently equipped arm pieces never drag them away.
    if slug in ARMOUR:
        for side in (-1,1):
            x=side*.112
            k.box((x,depth+.023,1.035),(.080,.048,.102),l)
            k.box((x,depth+.049,1.073),(.084,.012,.031),m)
            k.box((x,depth+.056,1.065),(.016,.009,.018),t)
    # The workshop mark is legible in relief even against polished metal.
    tag(k,0,depth+.022,1.318,.127,.144,l,'shield' if cut!='folio' else 'bar')
    glyph(k,d.emblem,0,depth+.037,1.324,.092,t)


def segment(k,a,b,start,end,r0,r1,m,sides=9):
    """Uncapped wearable sleeve extending between two rest-joint origins."""
    p=mix(a,b,start); q=mix(a,b,end)
    axis=unit(tuple(B-A for A,B in zip(p,q)))
    u=unit(cross(axis,(0,1,0)))
    v=cross(axis,u)
    vertices=[]
    for c,r in ((p,r0),(q,r1)):
        for i in range(sides):
            angle=tau*(i+.5)/sides
            vertices.append(tuple(c[j]+r*(u[j]*cos(angle)+v[j]*sin(angle)) for j in range(3)))
    faces=[];uv=[]
    for i in range(sides):
        n=(i+1)%sides
        faces.append((i,n,sides+n,sides+i))
        uv.append(((i/sides,0),( (i+1)/sides,0),((i+1)/sides,1),(i/sides,1)))
    k.add(vertices,faces,m,uv)


# Distinct equipment silhouettes sit outside the shoulder and travel with it.
# Each entry specifies the side and the hardware that identifies the ensemble
# at encounter scale, while the underlying sleeve remains a modular fitting.
SIGNATURES={
    'wick':('rack',1), 'veil':('shawl',-1), 'moth':('wing',0), 'bell':('bell',1),
    'crescent':('crescent',-1),'beak':('flasks',1),'wimple':('shawl',0),'mitre':('book',-1),
    'lamp':('lamp',1),'wrap':('needles',-1),'rook':('wing',-1),'brim':('reeds',1),
    'key':('keys',1),'hoop':('hoop',0),'fork':('fork',-1),'falcon':('wing',1),
    'scale':('coins',-1),'thistle':('thorns',0),'lantern':('lamp',0),'censer':('bell',0),
    'hood':('mantlet',-1),'spindle':('needles',0),'goggle':('flasks',0),'psalter':('book',1),
    'gate':('tower',-1),'ox':('horn',0),'mirror':('mirror',-1),'pipes':('reeds',0),
    'tower':('tower',0),'scarab':('carapace',0),'crown':('thorns',-1),'lunar':('crescent',0),
}


def shoulder_signature(k,design,s,base):
    kind,side=SIGNATURES[design.head]
    if side and side!=s:
        return
    x,y,z=add(base,(s*.035,0,0))
    m,t,l=design.shell,design.hardware,design.lining
    if kind in ('shawl','wing','mantlet','book','carapace'):
        length={'shawl':.285,'wing':.195,'mantlet':.19,'book':.14,'carapace':.125}[kind]
        shape='bar' if kind=='book' else 'leaf' if kind in ('wing','carapace') else 'point'
        for i in range(3):
            cx=x+s*(.024+i*.041)
            tag(k,cx,.060+.008*i,z+.007-i*.029,.121-i*.01,length,
                m if i%2==0 else (t if kind in ('wing','book','carapace') else l),shape)
        if kind in ('wing','carapace'):
            tube(k,(x,y,z+.045),(x+s*.16,y-.024,z+.13),.037,.002,t,6)
    elif kind in ('rack','flasks','reeds','needles','thorns','fork'):
        count={'rack':3,'flasks':2,'reeds':5,'needles':4,'thorns':4,'fork':2}[kind]
        for i in range(count):
            delta=i-(count-1)/2
            foot=(x+s*.053,y+.038*delta,z+.025)
            tip=add(foot,(s*(.025+.008*i),.012*delta,.093+.027*(i%3)))
            tube(k,foot,tip,.018 if kind not in ('thorns','fork') else .026,
                 .002 if kind in ('needles','thorns','fork') else .015,t if kind!='rack' else 'wax',6)
            if kind=='flasks': k.ell(add(foot,(0,.004,.03)),(.038,.028,.043),'glass',7,3)
            if kind=='rack': k.ell(add(tip,(0,0,.015)),(.012,.012,.024),'blood',6,3)
    elif kind in ('lamp','bell'):
        tip=(x+s*.125,.006,z+.043)
        tube(k,(x,0,z+.038),tip,.015,.011,t)
        tube(k,tip,add(tip,(0,0,-.048)),.008,.008,t)
        k.ell(add(tip,(0,0,-.078)),(.045,.04,.053),'glass' if kind=='lamp' else t,8,3)
        if kind=='lamp':
            for a in (-1,1):tube(k,add(tip,(a*.034,0,-.044)),add(tip,(a*.028,0,-.125)),.005,.006,m,5)
    elif kind in ('hoop','crescent','coins','keys'):
        c=(x+s*.060,.014,z+.050)
        if kind=='crescent':
            p=c
            for v in range(1,7):
                a=pi*(.17+v*.20)
                q=(c[0]+s*(.106*sin(a)),c[1],c[2]+.112*(1-cos(a)))
                tube(k,p,q,.019,.005 if v==6 else .019,t,6)
                p=q
        else:
            k.torus(c,.069 if kind=='hoop' else .049,.013,t,10,4)
            if kind=='coins':
                for j in (-1,0,1):k.ell((c[0]+.035*j,c[1]+.050,c[2]-.072+.011*j*j),(.024,.008,.030),t,7,3)
            if kind=='keys':
                tube(k,add(c,(0,0,-.045)),add(c,(s*.041,0,-.19)),.012,.012,t)
                k.box(add(c,(s*.054,0,-.171)),(.04,.024,.021),t)
    elif kind=='horn':
        bend=(x+s*.116,-.035,z+.02)
        tube(k,(x,0,z+.005),bend,.045,.026,'bone')
        tube(k,bend,add(bend,(s*.025,-.025,.102)),.026,.002,'bone')
    elif kind=='tower':
        k.box((x+s*.036,0,z+.013),(.169,.151,.130),m)
        for j in (-1,1): k.box((x+s*.041+j*.052,0,z+.091),(.03,.132,.045),t)
    elif kind=='mirror':
        k.ell((x+s*.052,.031,z+.024),(.112,.07,.112),t,9,4)
        k.ell((x+s*.052,.071,z+.024),(.095,.05,.093),'glass',9,4)


def arms(k,d):
    style=d.arms; m=d.shell;t=d.hardware;l=d.lining
    heft={'cloth':0,'leather':.002,'mail':.006,'plate':.011}[d.weight_class]
    for s,side in [(-1,'.L'),(1,'.R')]:
        shoulder,elbow,wrist,palm=[k.parts[n+side][0] for n in ('UpperArm','Forearm','Wrist','Palm')]
        k.use('UpperArm'+side)
        segment(k,shoulder,elbow,-.085,.45,.083+heft,.074+heft,m)
        segment(k,shoulder,elbow,.45,.92,.074+heft,.055+heft,l)
        k.ell(add(shoulder,(s*.009,0,.006)),(.084+heft,.083+heft,.083+heft),m,9,4)
        shoulder_signature(k,d,s,shoulder)
        if style in ('scales','fins','spurs','petals','pages','quills'):
            for j in range(3 if style!='spurs' else 2):
                p=mix(shoulder,elbow,.12+j*.17)
                tag(k,p[0]+s*.025,p[1]+.047,p[2],.139-j*.018,.109,m if j%2==0 else t,'leaf' if style in ('petals','quills') else 'shield')
        k.use('Forearm'+side)
        segment(k,elbow,wrist,.10,.58,.058+heft,.061+heft,m)
        segment(k,elbow,wrist,.58,.90,.061+heft,.041+heft,m)
        segment(k,elbow,wrist,.82,.92,.048+heft,.044+heft,t)
        for j in range(2 if style in ('ties','bands','cuffs','scales') else 1):
            v=.20+j*.26
            segment(k,elbow,wrist,v,v+.062,.064+heft,.064+heft,t)
        p=mix(elbow,wrist,.50)
        p=add(p,(s*.023,.051+heft,.012))
        if style in ('vials','pipes','quills','lamps','forks'):
            count={'vials':2,'pipes':3,'quills':4,'lamps':1,'forks':2}[style]
            for j in range(count):
                a=add(p,(s*(j-(count-1)/2)*.026,0,-.042))
                b=add(a,(-s*.037,.012,.071+.014*j))
                tube(k,a,b,.015 if style!='lamps' else .030,.002 if style=='quills' else .014,l if style=='forks' else t)
                if style in ('lamps','vials'):k.ell(b,(.017,.018,.027),'glass',6,3)
        elif style in ('keys','bells','stars'):
            if style=='keys':
                k.torus(p,.027,.008,t,8,4)
                tube(k,add(p,(0,0,-.023)),add(p,(s*.026,0,-.065)),.009,.009,t)
            if style=='bells':
                for u in (-1,1):k.ell(add(p,(.021*u,.01,0)),(.023,.021,.034),t,7,3)
            if style=='stars':
                for j in range(5):
                    a=tau*j/5
                    tube(k,p,add(p,(sin(a)*.047,0,cos(a)*.047)),.013,.002,t,4)
        elif style in ('spurs','fins','petals','pages','ties','scales'):
            if style in ('spurs','fins'):
                tube(k,add(p,(0,-.021,.009)),add(p,(s*.066,-.014,.083)),.022,.003,t,5)
            tag(k,p[0],p[1],p[2],.086,.111,t if style!='ties' else l,'leaf' if style=='petals' else 'shield')
        else:
            glyph(k,d.emblem,*p,.072,t)
        k.use('Wrist'+side)
        segment(k,elbow,wrist,.94,1.04,.041+heft,.039+heft,l)
        k.use('Palm'+side)
        # The hand is palm-down at bind. Cover the dorsum and leave the MCP
        # crease and fingers free for optical or controller-driven articulation.
        k.ell(add(palm,(0,-.004,.017)),(.042+heft*.35,.038,.011+heft*.20),m,8,3)
        tube(k,add(palm,(-.025,.001,.025)),add(palm,(.025,.001,.025)),.004,.004,t,5)


def legs(k,d):
    style=d.legs;m=d.shell;t=d.hardware;l=d.lining
    k.use('Pelvis')
    skirt={'wraps':.76,'tassets':.77,'split':.70,'waders':.83,'clogs':.82,'gaiters':.81,'boots':.80,'cuisses':.78,'greaves':.82}[style]
    loft(k,[(skirt,.175,.119),(.91,.165,.132),(1.025,.149,.116)],l)
    if style in ('tassets','split','cuisses'):
        for s in (-1,1):
            tag(k,s*.103,.117,.78,.153,.22 if style!='split' else .33,m,'point' if style=='split' else 'shield')
    for s,side in [(-1,'.L'),(1,'.R')]:
        hip,knee,ankle=[k.parts[n+side][0] for n in ('Thigh','Shin','Foot')]
        k.use('Thigh'+side)
        segment(k,hip,knee,.07,.5,.090,.079,l)
        segment(k,hip,knee,.5,.95,.079,.056,l)
        if style not in ('wraps','clogs'):
            p=mix(hip,knee,.46)
            tag(k,p[0],p[1]+.067,p[2],.119,.27 if style in ('cuisses','tassets') else .18,m,'leaf' if style=='split' else 'shield')
        k.use('Shin'+side)
        segment(k,knee,ankle,.03,.35,.065,.073,m)
        segment(k,knee,ankle,.35,.96,.073,.046,m)
        if style in ('greaves','tassets','cuisses'):
            tag(k,knee[0],knee[1]+.046,knee[2]-.025,.126,.135,t,'leaf')
            tube(k,(knee[0],.065,knee[2]-.086),(ankle[0],.047,ankle[2]+.022),.015,.006,t)
        else:
            bands={'boots':2,'wraps':5,'gaiters':4,'waders':1,'clogs':3,'split':2}[style]
            for i in range(bands):
                f=.13+i*.15
                radius=.075 if f<.5 else .066
                segment(k,knee,ankle,f,f+.043,radius,radius,t if i==0 else l)
        if s>0:
            # One atelier badge on the outer upper greave leaves the other knee free.
            tag(k,knee[0],.073,knee[2]-.114,.085,.098,l)
            glyph(k,d.emblem,knee[0],.087,knee[2]-.109,.062,t)
        if d.weight_class=='plate':
            # Overlapping articulated lames set the plated greaves apart.
            for i in range(3):
                p=mix(knee,ankle,.32+.15*i)
                tag(k,p[0],.072-i*.004,p[2],.128-i*.009,.080,m,'shield')
        if d.head=='mitre':
            for i in range(2):
                p=mix(knee,ankle,.33+.28*i)
                k.box((p[0],.072,p[2]),(.057,.018,.034),'bone')
        k.use('Foot'+side)
        k.ell((ankle[0],.061,.066),(.063,.121,.061),l if style=='split' else m,8,4)
        if style in ('clogs','boots','greaves','waders'):
            k.ell((ankle[0],.134,.048),(.064,.086,.045),t if style=='greaves' else m,8,3)


def piece(slug,slot):
    k=Kit()
    for name,(parent,pivot) in joints(slot).items():
        k.part(name,blender(pivot),parent)
    if slot=='body':body(k,SETS[slug],slug)
    else:{'head':head,'arms':arms,'legs':legs}[slot](k,SETS[slug])
    return k
