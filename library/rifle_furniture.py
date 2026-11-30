"""Carved fore-ends and their integral mineral inlay. Art axes are X across, Y along, Z up."""
from math import cos, pi, sin

# Fraction of the fore-end length, half width, underside and upper edge.
# The Oracle has a walnut Schnabel nose. The Projector has a long hollow flute
# between the ridge and its deeper keel. Both narrow below the support hand.
SECTIONS = {
    'dolmen_oracle': ((0,.022,.073,.100),(.08,.031,.065,.106),(.25,.034,.059,.105),
                      (.44,.032,.063,.102),(.65,.028,.070,.100),(.80,.024,.074,.097),
                      (.88,.027,.068,.098),(.96,.031,.059,.100),(1,.023,.071,.098)),
    'triune_obelisk': ((0,.021,.075,.103),(.075,.032,.067,.110),(.18,.034,.061,.112),
                       (.35,.033,.064,.111),(.60,.028,.068,.108),(.79,.025,.074,.103),
                       (.91,.025,.077,.099),(1,.017,.083,.097)),
    'chimes_of_ice': ((0,.022,.077,.103),(.07,.026,.075,.109),(.20,.026,.076,.110),
                      (.34,.026,.076,.110),(.48,.026,.076,.110),(.62,.026,.076,.110),
                      (.76,.026,.076,.110),(.86,.023,.080,.106),(1,.018,.085,.100)),
    'comet_brood': ((0,.022,.076,.104),(.09,.028,.071,.110),(.21,.028,.072,.111),
                    (.35,.028,.072,.111),(.49,.028,.072,.111),(.63,.028,.072,.111),
                    (.77,.028,.072,.111),(.89,.024,.076,.106),(1,.018,.082,.101)),
}


def orient(points, faces, target):
    """Orient plate triangles toward the given outward surface normal."""
    oriented=[]
    for face in faces:
        a,c,d=(points[i] for i in face[:3])
        u=[c[j]-a[j] for j in range(3)]
        v=[d[j]-a[j] for j in range(3)]
        n=(u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0])
        oriented.append(face if sum(n[i]*target[i] for i in range(3))>0 else face[::-1])
    return oriented


def set_jewel(b, corners, sign, metal, jewel, shape):
    """Replace a whole flank panel with a cut seat, raised lip and faceted table."""
    # Outline runs clockwise in the local Y/Z plane. Its outer eight points
    # follow the parent wood panel right up to the next station and bevel.
    lower_a,lower_b,upper_b,upper_a=corners
    midpoint=lambda a,b: tuple((u+v)*.5 for u,v in zip(a,b))
    outer=[midpoint(lower_a,upper_a),upper_a,midpoint(upper_a,upper_b),upper_b,
           midpoint(upper_b,lower_b),lower_b,midpoint(lower_b,lower_a),lower_a]
    x,y,z=(sum(p[i] for p in corners)*.25 for i in range(3))
    if shape=='marquise':
        footprint=[(-1,0),(-.50,.61),(0,1),(.50,.61),(1,0),(.50,-.61),(0,-1),(-.50,-.61)]
        ry,rz=.011,.0048
    else:
        footprint=[(cos(pi-j*pi/4),sin(pi-j*pi/4)) for j in range(8)]
        ry,rz=.0075,.0062
    rings=[outer]
    # The seat descends below the parent face, then rises to the metal lip.
    for radius,depth in ((1.22,0),(1.13,-.0017),(1.02,.0016),(.82,.0016),(.71,-.0006),(.46,.0012)):
        rings.append([(x+sign*depth,y+ry*radius*u,z+rz*radius*v) for u,v in footprint])
    points=[p for ring in rings for p in ring]
    faces=[]
    materials=[]
    for j,mat in enumerate(('iron','iron',metal,metal,'iron',jewel)):
        for i in range(8):
            n=(i+1)%8
            faces.append((8*j+i,8*j+n,8*j+n+8,8*j+i+8))
            materials.append(mat)
    faces.append(tuple(range(48,56)))
    materials.append(jewel)
    start=len(b.kit.materials)
    b.kit.add(points,orient(points,faces,(sign,0,0)),metal)
    b.kit.materials[start:]=materials


def oracle_eye(b, corners, sign):
    """Carve a hood and lower lid directly into one walnut cheek panel."""
    low0,low1,high1,high0=corners
    def mix(a,b,t):
        return tuple(u+(v-u)*t for u,v in zip(a,b))
    def point(u,v,relief):
        x,y,z=mix(mix(low0,low1,u),mix(high0,high1,u),v)
        return (x+sign*relief,y,z)
    outline=[(0,.50),(0,1),(.5,1),(1,1),(1,.5),(1,0),(.5,0),(0,0)]
    eyelid=[(.08,.41),(.28,.75),(.48,.88),(.72,.72),(.92,.49),(.73,.31),(.51,.20),(.30,.26)]
    opening=[(.13,.43),(.32,.62),(.49,.71),(.68,.62),(.86,.48),(.69,.36),(.51,.28),(.34,.32)]
    rings=[[point(u,v,0) for u,v in outline],
           [point(u,v,-.0015) for u,v in eyelid],
           [point(u,v,.004 if i<4 else .0014) for i,(u,v) in enumerate(eyelid)],
           [point(u,v,-.0007) for u,v in opening]]
    # The tilted pupil lies below the carved hood. The iris is dark oxidised
    # copper and its adjoining almond-shaped whites are dull old ivory.
    for ru,rv,d in [(.095,.185,-.0014),(.026,.151,-.0009)]:
        rings.append([point(.54+ru*cos(pi-i*pi/4)+.014*sin(pi-i*pi/4),
                            .48+rv*sin(pi-i*pi/4),d) for i in range(8)])
    points=[p for ring in rings for p in ring]
    faces=[]; materials=[]
    for row,skin in enumerate(('wood','hide','wood','bone','brass')):
        for i in range(8):
            j=(i+1)%8
            faces.append((row*8+i,row*8+j,row*8+8+j,row*8+8+i))
            materials.append(skin)
    faces.append(tuple(range(40,48)))
    materials.append('iron')
    start=len(b.kit.materials)
    b.kit.add(points,orient(points,faces,(sign,0,0)),'wood')
    b.kit.materials[start:]=materials


def phalanges(b,rings):
    """Sweep a sequence of ivory phalanges across the concave wooden flute."""
    # A narrow dark root, flattened knuckle and second pencil-thin fork are
    # deliberately asymmetric. The strips bed through the channel at both ends.
    for row in range(1,6):
        for hand in (1,-1):
            width0, y0, low0 = rings[row][1]
            width1, y1, low1 = rings[row+1][1]
            high0=rings[row][4][2]
            high1=rings[row+1][4][2]
            def pos(t,h,depth):
                width=width0+(width1-width0)*t
                low=low0+(low1-low0)*t
                high=high0+(high1-high0)*t
                return (hand*(width+depth), y0+(y1-y0)*t, low+(high-low)*h)
            a=pos(.08,.98,-.0024)
            knuckle=pos(.43,.56,.0023)
            tip=pos(.90,-.08,-.0024)
            b.rod(a,knuckle,.0037,'bone',.0053,6)
            b.rod(knuckle,tip,.0052,'bone',.0019,6)
            b.rod(knuckle,pos(.72,.16,-.0024),.0028,'bone',.0011,5)
            b.kit.ell(knuckle,(.0039,.0064,.0046),'bone',sides=7,rings=3)


def carved_fore_end(b,key,length):
    sections=SECTIONS[key]
    start=.169
    end=length*({'dolmen_oracle':.90,'triune_obelisk':.857,
                 'chimes_of_ice':.87,'comet_brood':.90}[key])
    if key=='dolmen_oracle':
        base,spine,cap='wood','wood','bone'
    elif key=='triune_obelisk':
        base,spine,cap='wood','iron','brass'
    else:
        base,spine,cap='iron','iron',('bone' if key=='chimes_of_ice' else 'brass')
    channel=key=='triune_obelisk'
    rings=[]
    for t,width,low,high in sections:
        y=start+(end-start)*t
        height=high-low
        # The continuous concave cheek of the Projector catches two lines of light.
        profile=[(.55,0),(1,.25)]
        if channel:
            profile.extend([(.90,.44),(.86,.57),(1,.74)])
        else:
            profile.append((1,.74))
        profile.extend([(.69,.97),(0,1)])
        profile+=[(-w,h) for w,h in reversed(profile[:-1])]
        rings.append([(width*w,y,low+height*h) for w,h in profile])
    if channel:
        phalanges(b,rings)
    stride=len(rings[0])
    points=[p for ring in rings for p in ring]
    faces=[]; materials=[]
    face0=tuple(range(stride))
    faces+=orient(points,[face0],(0,-1,0));materials.append(cap)
    # On mineral fore-ends the central run of five equal-sided panels is the bed.
    for row in range(len(rings)-1):
        for i in range(stride):
            n=(i+1)%stride
            ids=(row*stride+i,(row+1)*stride+i,(row+1)*stride+n,row*stride+n)
            outer=[points[j] for j in ids]
            on_eye=key=='dolmen_oracle' and row==2
            if on_eye and i in (1,stride-3):
                sign=1 if i==1 else -1
                if sign<0:
                    outer=[outer[3],outer[2],outer[1],outer[0]]
                oracle_eye(b,outer,sign)
                continue
            on_gem=key in ('chimes_of_ice','comet_brood') and 2<=row<6
            if on_gem and i in (1,stride-3):
                sign=1 if i==1 else -1
                if sign<0:
                    outer=[outer[3],outer[2],outer[1],outer[0]]
                set_jewel(b,outer,sign,'brass' if key=='comet_brood' else 'steel',
                          'blood' if key=='comet_brood' else 'glass',
                          'marquise' if key=='chimes_of_ice' else 'round')
                continue
            # Ring order is counterclockwise viewed from the nose.
            faces.append(ids)
            material=base
            if row==len(rings)-2:
                material=cap
            elif channel and i in (2,stride-4):
                material=spine
            materials.append(material)
    face1=tuple(range(len(points)-stride,len(points)))
    faces+=orient(points,[face1],(0,1,0));materials.append(cap)
    first=len(b.kit.materials)
    b.kit.add(points,faces,base)
    b.kit.materials[first:]=materials
