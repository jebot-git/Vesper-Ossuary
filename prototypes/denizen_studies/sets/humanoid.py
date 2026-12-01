"""Articulated Y-up figure for the alternate casts. Measurements are in metres."""
from math import atan2, cos, degrees, dist, hypot, radians, sin


def lerp(a, b, t):
    return tuple(x+(y-x)*t for x,y in zip(a,b))


def offset(p, x=0, y=0, z=0):
    return (p[0]+x,p[1]+y,p[2]+z)


def figure(height=1.75, bulk=1, stance='stride', pose='idle', side=1, seed=0):
    """Return anatomy and graft sockets, with the working hand on the selected side.

    A nominal height describes the standing adult. Kneeling and stooping reduce
    measured height. Pose names are phases within a walking or striking cycle.
    """
    if stance not in ('stride','stoop','brace','kneel','stalk','sway'):
        raise ValueError(f'Unknown stance {stance}')
    if pose not in ('idle','plant','pass','lift','tell','strike','recover'):
        raise ValueError(f'Unknown pose {pose}')
    if height <= 0 or bulk <= 0 or side not in (-1,1):
        raise ValueError('Expected positive height and bulk, and a signed side')
    size=height/1.75
    seed=int(seed)
    parts=[]
    def add(kind,p,r,material=0,tilt=0,pitch=0):
        part=[kind,*[round(c*size,5) for c in (*p,*r)],material,round(tilt,3)]
        if abs(pitch)>.001:
            part.append(round(pitch,3))
        parts.append(part)
    def segment(kind,distal,proximal,width,depth,material=0):
        dx,dy,dz=(b-a for a,b in zip(distal,proximal))
        add(kind,lerp(distal,proximal,.5),(width,dist(distal,proximal)*.56,depth),
            material,-degrees(atan2(dx,dy)),degrees(atan2(dz,hypot(dx,dy))))
    active=side
    crouch={'stride':.03,'stoop':.14,'brace':.15,'kneel':.46,'stalk':.26,'sway':.04}[stance]
    lean={'stride':.04,'stoop':.22,'brace':.075,'kneel':.055,'stalk':.17,'sway':-.045}[stance]
    stride={'stride':.14,'stoop':.07,'brace':.10,'kneel':.19,'stalk':.16,'sway':.045}[stance]
    travel={'idle':0,'plant':1,'pass':.05,'lift':-.80,'tell':-.30,'strike':.95,'recover':.18}[pose]
    shift={'idle':0,'plant':.055,'pass':-.035,'lift':-.085,'tell':-.075,'strike':.075,'recover':.035}[pose]
    crouch+= {'idle':0,'plant':.055,'pass':0,'lift':-.012,'tell':.09,'strike':.035,'recover':.095}[pose]
    lean+= {'idle':0,'plant':.025,'pass':0,'lift':.015,'tell':-.06,'strike':.13,'recover':.05}[pose]
    # Vary proportions independently of overall size. This changes limb reaches
    # and attachment landmarks together, including on the articulated study poses.
    leg_bias=.022*((seed%7)-3)
    shoulder_span=1+.046*((seed//2)%7-3)
    hip_span=1+.037*((seed//3)%7-3)
    arm_length=1+.053*((seed//5)%7-3)
    hip_y=.91+leg_bias-crouch
    shoulder_y=1.445-crouch-max(0,lean)*.24
    cant=active*(.019+.005*(seed%5))
    spread=.105+(.085 if stance=='brace' else .025)
    torso_x=active*shift+(active*.065 if stance=='sway' else 0)
    pelvis=(active*shift*.55,hip_y,.012)
    sternum=(torso_x,shoulder_y-.115,lean)
    neck=(torso_x+cant,shoulder_y+.012,lean+.01)
    head=(neck[0]+cant*.4,neck[1]+.164,neck[2]+.025+max(0,lean)*.18)
    # Continuous masses from the iliac crest into the lower ribs and throat.
    add('basin',pelvis,(.153*bulk*hip_span,.142,.118*bulk),0,active*4)
    add('egg',lerp(pelvis,sternum,.44),(.124*bulk,.22,.102*bulk),0,-active*4)
    add('thorax',sternum,(.193*bulk*shoulder_span,.229-leg_bias*.32,.127*bulk),0,active*3.5,degrees(atan2(lean,.54)))
    segment('muscle',neck,offset(head,0,-.046,-.016),.058,.061)
    for s in (-1,1):
        add('egg',offset(sternum,s*.083*bulk,.06,.085*bulk),(.096*bulk,.074,.047),0,s*7)
        segment('muscle',offset(neck,s*.14*bulk,-.042,.022),offset(neck,s*.028,.015,.048),.018,.016,1)
        add('egg',offset(sternum,s*.091*bulk,.051,-.085*bulk),(.083*bulk,.12,.038),0,s*-17)
        add('egg',offset(pelvis,s*.074*bulk,-.032,-.064),(.082*bulk,.105,.067),0)
    for n in range(5):
        station=lerp(pelvis,sternum,.25+n*.16)
        add('egg',offset(station,0,0,-.096*bulk),(.018,.021,.022),1)
    # Cranial vault, wedge of jaw and recessed orbital landmarks establish a face
    # even when an authored organ displaces its cheek or grows through the neck.
    skull_w=.085*(1+.035*((seed%5)-2))
    add('skull',head,(skull_w,.109,.094),0,active*(-4 if stance=='sway' else 2))
    jaw=offset(head,0,-.066,.038)
    add('jaw',jaw,(.069,.065,.060))
    for s in (-1,1):
        add('egg',offset(head,s*skull_w,.001,-.003),(.019,.032,.014),0,s*12)
        add('egg',offset(head,s*.036,.005,.081),(.028,.014,.011),3,s*-7)
        add('egg',offset(head,s*.035,.005,.090),(.012,.008,.006),1)
        add('muscle',offset(head,s*.035,.020,.082),(.009,.030,.015),0,s*76)
        add('egg',offset(head,s*.049,-.021,.067),(.030,.022,.021),0,s*18)
    add('muscle',offset(head,0,-.014,.091),(.013,.036,.020))
    add('egg',offset(head,0,-.066,.094),(.031,.005,.006),3)
    sockets={'head':head,'jaw':jaw,'chest':offset(sternum,0,0,.112*bulk),
             'back':offset(sternum,0,.026,-.10*bulk),'pelvis':pelvis}
    for s in (-1,1):
        lead=s==active
        sign=1 if lead else -1
        hip=offset(pelvis,s*.107*bulk*hip_span,-.027,0)
        ankle=(s*spread,.086,sign*(stride+.12*travel))
        knee=(s*(spread+.018),.505+leg_bias*.5-crouch*.52,.06+crouch*.58+sign*(stride*.5+.09*travel))
        if stance=='kneel' and not lead:
            knee=(hip[0]-.025*s,.075,.075)
            ankle=(hip[0]+.035*s,.105,-.30)
        if pose in ('pass','lift') and lead:
            lift=.105 if pose=='pass' else .195
            ankle=offset(ankle,0,lift,.008)
            knee=offset(knee,0,lift*.80,lift*.65)
        segment('muscle',knee,hip,.080*bulk,.090*bulk)
        add('egg',knee,(.055*bulk,.062,.054),0)
        add('egg',offset(knee,0,-.003,.040),(.036,.041,.016),1)
        segment('shank',ankle,knee,.056*bulk,.065*bulk)
        add('foot',offset(ankle,0,-.040,.054),(.057*bulk,.049,.119),0)
        add('egg',offset(ankle,-s*.022,-.055,.128),(.031,.023,.052),1)
        shoulder=offset(neck,s*.19*bulk*shoulder_span,-.052+sign*.012,-.018)
        elbow=offset(shoulder,s*.061,-.265,-sign*(stride*.52+.06*travel))
        wrist=offset(elbow,s*.032,-.220,.082-sign*.075*travel)
        if stance in ('stoop','stalk') and not lead:
            wrist=offset(wrist,0,.070,.135)
        if lead and pose=='tell':
            elbow=offset(shoulder,s*.16,-.082,-.08)
            wrist=offset(elbow,s*.018,.16,.056)
        elif lead and pose=='strike':
            elbow=offset(shoulder,s*.064,-.09,.255)
            wrist=offset(elbow,-s*.083,.015,.22)
        elif lead and pose=='recover':
            elbow=offset(shoulder,s*.125,-.205,.09)
            wrist=offset(elbow,-s*.069,-.12,.154)
        elif not lead and pose in ('tell','strike'):
            wrist=offset(wrist,-s*.115,.18,.09)
        elbow_base=elbow
        elbow=lerp(shoulder,elbow,arm_length)
        wrist=tuple(e+(w-b)*arm_length for e,w,b in zip(elbow,wrist,elbow_base))
        add('egg',shoulder,(.076*bulk,.088,.085*bulk),0,s*-12)
        segment('muscle',elbow,shoulder,.052*bulk,.061*bulk)
        add('egg',elbow,(.041,.044,.043),0)
        segment('muscle',wrist,elbow,.041*bulk,.049*bulk)
        palm=offset(wrist,0,-.037,.017)
        add('palm',palm,(.042,.058,.024),0,s*6)
        for digit in range(4):
            start=offset(palm,s*(-.026+.017*digit),-.039,.002)
            end=offset(start,s*(digit-1.6)*.006,-(.056-.008*abs(digit-1)),.021)
            segment('finger',end,start,.0085,.009,0)
        segment('finger',offset(palm,-s*.060,-.027,.023),offset(palm,-s*.028,.022,0),.012,.013,0)
        prefix='' if lead else 'off'
        for name,value in [('hip',hip),('shoulder',shoulder),('hand',palm),
                           ('elbow',elbow),('knee',knee),('foot',ankle)]:
            sockets[prefix+name]=value
    return parts,{name:tuple(v*size for v in loc) for name,loc in sockets.items()}
