"""Combat choreography in frames at 30 Hz. Joint names belong to the shipping skins."""
from math import cos, sin, tau
from typing import NamedTuple


class Profile(NamedTuple):
    attack: str
    weapon: str
    weak: str
    movement: str = 'dodge'


P = Profile
PROFILES = {
    'warden': P('crush', 'Elbow.L', 'Chest'),
    'ambulance_star': P('sweep', 'ray1', 'body'),
    'bridle_hound': P('tackle', 'head', 'head'),
    'candle_ewe': P('volley', 'head2', 'head1'),
    'carrion_chandler': P('volley', 'WickHead', 'WickHead'),
    'catafalque_kite': P('tackle', 'head', 'head'),
    'chasuble_ray': P('volley', 'head', 'head'),
    'choir_clam': P('volley', 'valve1', 'choir', 'fold'),
    'choir_twin': P('volley', 'Head', 'Head'),
    'cistern_cantor': P('volley', 'head', 'head'),
    'cistern_diver': P('volley', 'Forearm.R', 'Head'),
    'clockglass_widow': P('volley', 'head', 'head'),
    'cradle_widow': P('thrust', 'Jaw', 'Jaw'),
    'flue_keeper': P('volley', 'Forearm.L', 'Head'),
    'font_hydra': P('volley', 'neck2', 'neck2', 'fold'),
    'glass_lecturer': P('volley', 'Forearm.R', 'Head'),
    'grave_shingle': P('thrust', 'head', 'head'),
    'hearse_crab': P('sweep', 'claw.R', 'body'),
    'hearth_chimera': P('volley', 'FurnaceJaw', 'FurnaceJaw'),
    'hem_threader': P('thrust', 'head', 'head'),
    'incense_train': P('volley', 'car1', 'head'),
    'ink_surgeon': P('sweep', 'Forearm.R', 'Head'),
    'knuckle_pilgrim': P('tackle', 'Forearm.L', 'Head'),
    'lamp_medusa': P('volley', 'emitter.L', 'lens'),
    'lantern_garpike': P('tackle', 'head', 'head'),
    'last_archivist': P('crush', 'PressJaw', 'IndexArm'),
    'last_visitor': P('volley', 'Arm4', 'Pendulum'),
    'latch_bailiff': P('sweep', 'KeyBit', 'WardSeal'),
    'margin_mantis': P('sweep', 'scythe.L', 'head'),
    'marrow_notary': P('thrust', 'QuillArm', 'Root'),
    'marrow_parasol': P('volley', 'hood', 'hood'),
    'mirrorgraft': P('volley', 'ChoirEye2', 'ReturnIris'),
    'mortuary_bellows': P('volley', 'Forearm.R', 'Head'),
    'night_cartographer': P('thrust', 'Forearm.R', 'Head'),
    'obol_wasp': P('thrust', 'tail', 'head'),
    'organ_votary': P('volley', 'PipeBank', 'PipeBank'),
    'ossuary_surrogate': P('sweep', 'AuxForearm.R', 'Head'),
    'pall_crane': P('thrust', 'head', 'head'),
    'pallbearer_sow': P('sweep', 'sweep_tusk', 'head'),
    'peal_bat': P('volley', 'head', 'head'),
    'processional_hart': P('tackle', 'head', 'head'),
    'pulpit_runner': P('thrust', 'LanceArm', 'Lectern'),
    'quay_knocker': P('crush', 'Forearm.L', 'Head'),
    'reliquary_snail': P('volley', 'head', 'head'),
    'rosary_asp': P('thrust', 'head', 'neck'),
    'sacristy_terrapin': P('tackle', 'head', 'head'),
    'salter_of_names': P('sweep', 'Claw.L', 'Root'),
    'scarlet_almoner': P('volley', 'Forearm.L', 'Head'),
    'sexton_scorpion': P('crush', 'tail', 'body'),
    'shutter_saint': P('volley', 'Shutter.L', 'Root', 'fold'),
    'siphon_courser': P('tackle', 'head', 'head'),
    'sluice_beetle': P('tackle', 'head', 'head'),
    'thorn_abbess': P('sweep', 'BoughArm2', 'Root'),
    'tide_chorister': P('volley', 'Throat', 'Throat', 'fold'),
    'tithe_weight': P('crush', 'Forearm.L', 'Chest'),
    'triptych_lynx': P('tackle', 'head', 'head'),
    'undertow_usher': P('thrust', 'Forearm.L', 'Head'),
    'urn_groom': P('volley', 'Forearm.L', 'Head'),
    'vault_louse': P('tackle', 'head', 'head'),
    'velum_dancer': P('sweep', 'Forearm.L', 'Head'),
    'vesper_astronomer': P('volley', 'Forearm.L', 'Head'),
    'vestry_porter': P('crush', 'Forearm.R', 'Chest'),
    'votive_flea': P('tackle', 'head', 'head'),
    'wax_arbitrator': P('crush', 'Forearm.L', 'Head'),
    'wheel_penitent': P('thrust', 'Forearm.L', 'Chest'),
    'widows_oculus': P('volley', 'Emitter.L', 'Lens', 'fold'),
    'window_moth': P('volley', 'forewing.L', 'head'),
}

# Local Euler degrees. Bone +Y is up and +Z points toward the enemy's target.
# Each pair gives the added position of the leading joint at wind-up and contact.
STROKES = {
    'sweep': ((-15, 28, 10), (-27, -46, -20)),
    'crush': ((-44, -6, 8), (38, 9, -14)),
    'thrust': ((17, 14, 6), (-39, -9, -3)),
    'tackle': ((12, 0, -7), (-25, 4, 5)),
    'volley': ((-14, -6, 2), (9, 4, -2)),
}

# Frame, tell, contact, exposure. Holds allow the player to commit before release.
ATTACK_KEYS = [(0,0,0,0), (8,.23,0,0), (18,.94,0,0), (21,1,0,0), (24,1,0,0),
               (28,0,1,.7), (33,0,.86,1), (39,0,.25,.85), (48,0,0,0)]
COUNTER_KEYS = [(0,0,0,0), (8,.8,0,0), (13,1,0,0), (15,1,0,0), (20,0,1,.85),
                (24,0,.65,1), (31,0,.18,.45), (36,0,0,0)]
STAGGER_KEYS = [(0,0,0,0), (4,0,1,.74), (8,0,.55,1), (15,0,.38,1),
                (24,0,.32,1), (30,0,.18,.55), (36,0,0,0)]
DODGE_KEYS = [(0,0,0,0), (5,1,0,0), (12,0,1,.8), (15,0,1,1),
              (18,0,.97,.83), (24,0,.36,.35), (30,0,0,0)]

# Positive travel raises the mechanism during the tell; negative travel seats it at release.
SLIDES = {('last_archivist','PressJaw'):(.065,.083), ('organ_votary','PipeBank'):(.048,.052)}

# Fixed hinges preserve their axes. Signs on mirror lids differ between rigs.
LIDS = {
    'widows_oculus': {'UpperLid': (-90,0,0), 'LowerLid': (90,0,0)},
    'mirrorgraft': {'MirrorLid.L': (0,79,0), 'MirrorLid.R': (0,-79,0)},
    'lamp_medusa': {'shutter.L': (0,-85,0), 'shutter.R': (0,85,0)},
    'shutter_saint': {'Shutter.L': (0,53,0), 'Shutter.R': (0,-53,0)},
    'choir_clam': {'valve1': (35,0,0), 'valve2': (-27,0,0)},
    'hearth_chimera': {'FurnaceJaw': (-34,0,0)},
}
HOVER = {'window_moth','peal_bat','chasuble_ray','catafalque_kite','obol_wasp',
         'lamp_medusa','lantern_garpike','last_visitor'}
GLIDE = HOVER | {'wheel_penitent','last_archivist','marrow_notary','hem_threader',
                 'carrion_chandler','incense_train','reliquary_snail','rosary_asp'}


def beats(keys, frame):
    for a,b in zip(keys,keys[1:]):
        if frame <= b[0]:
            t=(frame-a[0])/(b[0]-a[0])
            u=t*t*(3-2*t)
            return tuple(lo+(hi-lo)*u for lo,hi in zip(a[1:],b[1:]))
    return keys[-1][1:]

def hound_cycle(clip,phase,name,sway,tell):
    """The diagonal pairs exchange support as the head counterbalances the trot."""
    wave=sin(tau*phase)
    breath=.5-.5*cos(tau*phase)
    side=-1 if name.endswith('.R') else 1
    a=(0,0,0)
    offset=(0,0,0)
    if clip=='advance':
        # The injured diagonal catches early; the pelvis drives first, then
        # the forefeet brake and the muzzle settles back into the bridle.
        if name.startswith(('fore.','hind.')):
            fore=name.startswith('fore.')
            t=tau*phase+(0 if side>0 else .94*tau/2)+(0 if fore else tau/2+.29)
            stride=sin(t)+.19*sin(2*t+.45)
            a=((21 if fore else 26)*stride,0,side*(4 if fore else 6)*max(stride,0))
        elif name=='body':
            a=(4*sin(2*tau*phase),2.6*wave,3.2*sway)
            offset=(.024*sway,0,.013*sin(2*tau*phase-.38))
        elif name=='head':
            a=(-5*sin(2*tau*phase-.50),-3*sway,-4*wave)
        elif name=='mandible':
            a=(5+6*(.5-.5*cos(2*tau*phase-.85))**2,0,0)
    elif clip=='omen':
        if name=='head': a=(-19*tell,5*tell,0)
        elif name=='mandible': a=(22*tell,0,0)
        elif name.startswith('hind.'): a=(-16*tell,0,0)
        elif name.startswith('fore.'): a=(10*tell,0,0)
    else:
        if name=='body': a=(1.8*breath,0,1.4*wave)
        elif name=='head': a=(-5*breath,2*wave,-2.4*breath)
        elif name=='mandible':
            swallow=(.5-.5*cos(tau*phase-.55))**5
            a=(3+11*swallow,0,0)
    return a,offset


def clam_cycle(clip,phase,name,sway,tell):
    """A grounded siphon supports two independently hinged valves and the choir."""
    breath=.5-.5*cos(tau*phase)
    if clip=='advance':
        # The rear shell follows the front shell's push on the second beat.
        front,rear=.32*breath,.24*(.5-.5*cos(tau*phase-.6))
        lift=.012*breath
    elif clip=='omen':
        front,rear=tell,.88*tell
        lift=.033*tell
    else:
        front,rear=.13*breath,.10*breath
        lift=.007*breath
    if name=='valve1': return (35*front,0,0),(0,0,0)
    if name=='valve2': return (-27*rear,0,0),(0,0,0)
    if name=='choir': return (0,0,2*sway if clip=='advance' else 0),(0,lift,0)
    return (0,0,0),(0,0,0)


def moth_cycle(clip,phase,name,sway,tell):
    # The heavy lead panes catch air before the trailing cloth tightens.
    side=-1 if name.endswith('.R') else 1
    t=tau*phase
    if name.startswith(('forewing','hindwing')):
        fore=name.startswith('forewing')
        beat=t*(2 if clip=='advance' else 1)-(0 if fore else .63)
        flap=sin(beat)+.24*sin(2*beat+.4)
        spread=31 if clip=='advance' else 12
        fold=24*tell if clip=='omen' else 0
        return (3*cos(beat),side*(3*cos(beat)-fold),side*(spread*flap+fold)),(0,0,0)
    if name=='head':return (-4*cos(t-.45),4*sin(t),0),(0,0,0)
    if name=='body':
        return (3*cos(t),0,2*sway),(.012*sway,.018*(1-cos(t)),0)
    return (0,0,0),(0,0,0)


def surgeon_cycle(clip,phase,name,sway,tell):
    # The operating arm remains poised while the smaller arms palpate in order.
    t=tau*phase
    side=-1 if name.endswith('.R') else 1
    if name.startswith(('AuxArm','AuxForearm')):
        lead=.6 if name.startswith('AuxForearm') else 0
        beat=t-side*.82-lead
        pinch=(.5+.5*sin(beat))**3
        return (-7-16*pinch,side*(6*cos(beat)+12*tell),side*(6+9*pinch)),(0,0,0)
    if clip=='advance':
        return advance_angles('ink_surgeon',name,phase,sway,(0,0,0)),(0,0,0)
    if name=='Head':return (-4-4*cos(t-.55)+8*tell,6*sin(t-.40),-3*sin(t)),(0,0,0)
    if name=='Chest':return (3*(1-cos(t)),3*sway+16*tell,2*sin(t)),(0,0,0)
    if name=='Arm.R':return (-3*sin(t),-12*tell,11*tell),(0,0,0)
    if name=='Forearm.R':return (-6-3*cos(t)-24*tell,10*tell,0),(0,0,0)
    return (0,0,0),(0,0,0)


BEAST_CYCLES={'bridle_hound':hound_cycle,'choir_clam':clam_cycle,
              'window_moth':moth_cycle,'ink_surgeon':surgeon_cycle}

def advance_angles(slug, name, phase, sway, original):
    """Retarget the walking beat to articulated supports, trailing parts and wings."""
    joint=name.lower()
    side=-1 if joint.endswith('.r') else 1
    t=tau*phase
    stride=side*sin(t)
    profile=PROFILES[slug]
    # Heavy overhead strikers take a shorter step. Casters steady the firing
    # shoulder while their free arm counterbalances the hip.
    reach={'crush':.72,'volley':.82,'thrust':1.08}.get(profile.attack,1)
    if name=='Hips': return (2*cos(2*t),3*stride*reach,3*sway)
    if name=='Chest': return (-2*cos(2*t),-6*stride*reach,-3*sway)
    if name=='Head': return (2*cos(2*t),3*stride,1.5*sway)
    if joint.startswith('thigh.'): return (-20*stride*reach,0,side*2*max(0,stride))
    if joint.startswith('shin.'): return (26*reach*max(0,-side*cos(t)),0,0)
    if joint.startswith(('arm.','auxarm.')):
        beat=side*sin(t-(.7 if joint.startswith('aux') else 0))
        holds_cast=profile.attack=='volley' and name[-2:]==profile.weapon[-2:]
        return ((5 if holds_cast else 12)*beat,0,-2*sway)
    if joint.startswith(('forearm.','auxforearm.')):
        return (-5+5*side*cos(t),-3*stride,0)
    if joint.startswith(('fore.','hind.','aft.','mid.')):
        if joint.startswith(('hind.','aft.')): stride=-stride
        if joint.startswith('mid.'): stride=side*cos(t)
        return (18*stride,0,side*3*max(0,stride))
    ordinal=int(''.join(c for c in joint if c.isdigit()) or 0)
    if joint.startswith(('leg','shin','spring.')):
        step=stride*(-1 if ordinal%2 else 1)
        if joint.startswith('shin'): return (14*max(0,step),0,0)
        return (-7*step,12*step,side*9*max(0,step))
    if joint.startswith(('stilt','rootleg','ray','bougharm')) or (slug=='last_visitor' and joint.startswith('arm')):
        count=6 if slug=='last_visitor' else 3 if joint.startswith('stilt') else 5
        sweep=sin(t+tau*ordinal/count)
        return (7*sweep,5*cos(t+tau*ordinal/count),4*sweep)
    if 'wing' in joint or joint.startswith('fin.'):
        # Mirrored wing roots lift together. The trailing sail follows the leading edge.
        beat=sin(t-(.65 if joint.startswith('hind') else 0))
        return (3*beat,side*4*cos(t),side*(22 if 'wing' in joint else 14)*beat)
    if joint.startswith(('segment','car','ribbon','tail','tentacle','neck')):
        lag=.60 if joint.startswith('tentacle') else .42
        ripple=sin(t-ordinal*lag)
        return (3*cos(t-ordinal*lag),9*ripple,3*ripple)
    if name=='Pendulum': return (9*cos(t),0,-7*sway)
    if name=='Lens' and slug=='widows_oculus': return (3*cos(t),11*sin(t),0)
    if name in ('WickHead','Throat'): return (-8*sin(t),4*cos(t),0)
    if name in ('QuillArm','IndexArm'): return (5*cos(t),7*sin(t),2*sway)
    if name=='LanceArm': return (-9*cos(2*t),0,3*sway)
    if name in LIDS.get(slug,{}) and slug!='widows_oculus':
        return tuple(angle*.16*(.5-.5*cos(t)) for angle in LIDS[slug][name])
    return original


def pose(slug, profile, clip, name, cue, root, parent, driver, envelope):
    """Return bone-local degrees and metres for one beat of the encounter."""
    tell,hit,opened=envelope
    side=-1 if name.lower().endswith(('.r','_r')) else 1
    handed=-1 if profile.weapon.lower().endswith(('.r','_r')) else 1
    mobile=profile.movement=='dodge'
    attack=clip.startswith('attack_') or clip=='counter'
    if slug=='choir_clam' and name=='choir':
        # The three pearls rise into the gap at release and sink as the valves seat.
        stretch=opened if clip!='fold' else .25*tell
        return (6*hit,0,-4*stretch),(0,.058*stretch,0)
    if slug=='bridle_hound':
        if clip=='counter':
            # Brace the shoulders for the blockable cross-bite. The dodgeable
            # tackle spends its hind-leg extension driving the whole body.
            if name==root:return (0,0,0),(-.035*tell+.065*hit,0,-.028*tell+.13*hit)
            if name=='head':return (9*tell-17*hit,-24*tell+29*hit,-9*tell+15*hit),(0,0,0)
            if name.startswith(('fore.','hind.')):return (side*(6*tell-8*hit),0,side*3*hit),(0,0,0)
        if name=='mandible':
            gape=24*tell+3*hit if attack else 28*opened if clip=='stagger' else 8*tell
            return (gape,0,0),(0,0,0)
        if attack and name.startswith(('fore.','hind.')):
            fore=name.startswith('fore.')
            stride=(9*tell-23*hit) if fore else (-19*tell+22*hit)
            return (stride,0,side*3*hit),(0,0,0)
    hinge=LIDS.get(slug,{}).get(name)
    if hinge:
        aperture=max(tell*.70,opened)
        if slug=='choir_clam' and attack:
            aperture=.48*tell+opened
        if clip=='fold':
            aperture=.9*tell+.08*hit
        return tuple(v*aperture for v in hinge),(0,0,0)
    # The existing tell furnishes each body plan's asymmetric ready pose.
    load=(cue[0],cue[2],-cue[1])
    action=profile.attack
    pitch,yaw,roll=(0.,0.,0.)
    offset=(0,0,0)
    if attack:
        anticip,follow=STROKES[action]
        # A counter comes back from the opposite guard on the sweep and crush.
        lateral=-1 if clip=='counter' and action in ('sweep','crush') else 1
        amount=1 if name==profile.weapon else .46 if name==driver else 0
        strength=.86 if clip=='counter' else 1
        pitch,yaw,roll=(v*(tell-.25*hit) for v in load)
        pitch+=amount*strength*(anticip[0]*tell+follow[0]*hit)
        yaw+=amount*lateral*handed*(anticip[1]*tell+follow[1]*hit)
        roll+=amount*lateral*handed*(anticip[2]*tell+follow[2]*hit)
        if name=='Chest':
            pitch+=-5*tell+12*hit
            yaw+=handed*lateral*(12*tell-17*hit)
        if slug not in BEAST_CYCLES:
            # Load the planted side before the striking limb commits; release the
            # opposite support under the returning body. Fixed housings stay level.
            lower=name.lower()
            if lower.startswith(('thigh.','hind.','aft.')):
                pitch+=-11*tell+(8 if side==handed else 4)*hit
            elif lower.startswith('shin.'):
                pitch+=17*tell-5*hit
            elif lower.startswith(('leg','spring.','stilt')) and name!=profile.weapon:
                roll+=side*(7*tell-4*hit)
            elif ('wing' in lower or lower.startswith('fin.')) and name!=profile.weapon:
                roll+=side*(13*tell-19*hit)
            elif lower.startswith(('arm.','auxarm.','claw.')) and name!=driver and name!=profile.weapon:
                roll+=side*(9*tell-12*hit)
        if name==root and mobile:
            drive={'tackle':.46,'thrust':.19,'crush':.10,'sweep':.065,'volley':-.055}[action]
            # The collision controller applies tile travel. This displacement
            # stays local and returns to the planted rest pose after contact.
            offset=(0, (.095 if slug in HOVER else .065 if action=='tackle' else 0)*hit,
                    -.055*tell+drive*hit)
    elif clip=='stagger':
        # Lift lids/guards and throw the striking limb away from the opening.
        pitch,yaw,roll=(v*(opened*.85) for v in load)
        if name==profile.weapon or name==driver:
            pitch-=25*hit
            roll+=handed*(29*hit+12*opened)
        if name.lower() in ('chest','head','neck'):
            pitch-=16*hit
            yaw+=12*handed*hit
        if name==root and mobile:
            offset=(handed*.04*hit, .025*hit, -.17*hit)
    else:
        pitch,yaw,roll=(v*(.44*tell-.35*hit) for v in load)
        if name==profile.weapon or name==driver:
            pitch+=12*tell-24*hit
            roll+=handed*15*hit
        if name==root and mobile:
            lift=.11 if slug in HOVER else .012 if slug in GLIDE else .09
            offset=(handed*(-.055*tell+.34*hit),lift*opened,-.035*hit)
        lower=name.lower()
        if mobile and any(w in lower for w in ('thigh','shin','leg','fore.','hind.','spring')):
            roll+=side*(8*tell-17*opened)
            pitch+=side*9*hit
        if any(w in lower for w in ('wing','fin')):
            roll+=side*(-12*tell+24*hit)
    if (slug,name) in SLIDES:
        # The press follows its guide rods and the pipe rank recoils in its bed.
        # Both parts are mounted on vertical slides (local Y).
        lift,stroke=SLIDES[slug,name]
        if attack:
            return (0,0,0),(0,lift*tell-stroke*hit,0)
        return (0,0,0),(0,lift*.65*opened,0)
    if name==root:
        pitch=yaw=roll=0
    if slug=='latch_bailiff' and name=='GateGuard':
        yaw+=-37*opened
    return (pitch,yaw,roll),offset


def attack_overlap(slug,name,frame,keys):
    """Secondary muscles follow the lead surface; attack contact stays on its keyed frame."""
    side=-1 if name.endswith('.R') else 1
    delay=0
    if slug=='bridle_hound':
        delay=3 if name=='mandible' else 2 if name.startswith('fore.') else 0
    elif slug=='window_moth':
        delay=4 if name.startswith('hindwing') else 2 if name=='head' else 0
    elif slug=='ink_surgeon':
        delay=4 if name.startswith('AuxForearm') else 2 if name.startswith('AuxArm') else 0
    # Remap the tail of the delayed beat to arrive at rest on the last frame.
    end=keys[-1][0]
    t=max(0,frame-delay)*end/(end-delay)
    wind,contact,open_=beats(keys,t)
    if slug=='bridle_hound':
        if name=='head':return (4*wind-6*contact,5*wind,-5*contact)
        if name=='mandible':return (11*wind-3*contact+7*open_,0,0)
        if name.startswith('fore.'):return (side*(4*wind-6*contact),0,side*5*open_)
    if slug=='window_moth':
        if name.startswith('forewing'):return (-4*wind,side*9*wind,side*(28*wind-21*contact))
        if name.startswith('hindwing'):return (3*open_,side*6*contact,side*(22*wind-19*contact))
        if name=='head':return (-8*wind+9*contact,0,0)
    if slug=='ink_surgeon':
        if name.startswith('AuxArm'):return (-11*wind+7*contact,side*13*wind,side*(19*wind-21*contact))
        if name.startswith('AuxForearm'):return (-26*wind+13*open_,side*11*contact,side*7*wind)
        if name=='Head':return (-6*wind,12*wind-9*open_,5*contact)
    return (0,0,0)


class FloorContact:
    """Precompute each rigid part in joint space for the animated floor solve."""
    def __init__(self,rig,obj):
        import numpy as np
        bones=rig.data.bones
        self.bind={}
        self.cloud={}
        for bone in bones:
            parent=bone.parent
            self.bind[bone.name]=(parent.matrix_local.inverted()@bone.matrix_local
                                  if parent else bone.matrix_local.copy())
        points={bone.name:[] for bone in bones}
        for vertex in obj.data.vertices:
            owner=max(vertex.groups,key=lambda group:group.weight).group
            name=obj.vertex_groups[owner].name
            points[name].append(vertex.co[:])
        for name,verts in points.items():
            if verts:
                inverse=np.asarray(bones[name].matrix_local.inverted())
                self.cloud[name]=np.asarray(verts) @ inverse[:3,:3].T + inverse[:3,3]
        self.floor=min(v.co.z for v in obj.data.vertices)

    def correction(self, bones):
        import numpy as np
        transforms={}
        lowest=float('inf')
        for bone in bones:
            matrix=self.bind[bone.name]@bone.matrix_basis
            if bone.parent:
                matrix=transforms[bone.parent.name]@matrix
            transforms[bone.name]=matrix
            verts=self.cloud.get(bone.name)
            if verts is not None:
                row=np.asarray(matrix[2])
                lowest=min(lowest,float((verts@row[:3]).min())+row[3])
        return self.floor-lowest


def bake_combat(rig, obj, slug, cues):
    import bpy
    from math import radians
    profile=PROFILES[slug]
    bones=rig.pose.bones
    weapon=bones[profile.weapon]
    assert bones.get(profile.weak), (slug,profile.weak)
    root=next(p for p in bones if p.parent is None)
    driver=weapon.parent.name if weapon.parent and weapon.parent!=root else None
    floor=FloorContact(rig,obj) if slug not in HOVER and profile.movement!='fold' else None
    for clip,keys in ((f'attack_{profile.attack}',ATTACK_KEYS),('stagger',STAGGER_KEYS),
                      ('counter',COUNTER_KEYS),(profile.movement,DODGE_KEYS)):
        action=bpy.data.actions.new(clip)
        rig.animation_data_create().action=action
        for frame in range(keys[-1][0]+1):
            envelope=beats(keys,frame)
            for bone in bones:
                angles,offset=pose(slug,profile,clip,bone.name,cues.get(bone.name,(0,0,0)),
                                   root.name,bone.parent,driver,envelope)
                if slug in ('bridle_hound','window_moth','ink_surgeon') and (clip.startswith('attack_') or clip=='counter'):
                    follow=attack_overlap(slug,bone.name,frame,keys)
                    angles=tuple(base+extra for base,extra in zip(angles,follow))
                bone.rotation_mode='XYZ'
                bone.rotation_euler=tuple(map(radians,angles))
                bone.location=offset
                bone.keyframe_insert('rotation_euler',frame=frame,group=bone.name)
                if (slug,bone.name) in SLIDES or (slug,bone.name)==('choir_clam','choir'):
                    bone.keyframe_insert('location',frame=frame,group=bone.name)
            if floor:
                root.location.y+=max(0.,floor.correction(bones))
            root.keyframe_insert('location',frame=frame,group=root.name)
        track=rig.animation_data.nla_tracks.new()
        track.name=clip
        track.strips.new(clip,0,action)
        track.mute=True
        rig.animation_data.action=None
