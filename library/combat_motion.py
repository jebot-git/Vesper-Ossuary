"""Combat choreography in frames at 30 Hz. Joint names belong to the shipping skins."""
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
    'choir_clam': P('volley', 'valve1', 'body', 'fold'),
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
    'choir_clam': {'valve1': (27,0,0), 'valve2': (-22,0,0)},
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


def pose(slug, profile, clip, name, cue, root, parent, driver, envelope):
    """Return bone-local degrees and metres for one beat of the encounter."""
    tell,hit,opened=envelope
    side=-1 if name.lower().endswith(('.r','_r')) else 1
    handed=-1 if profile.weapon.lower().endswith(('.r','_r')) else 1
    mobile=profile.movement=='dodge'
    hinge=LIDS.get(slug,{}).get(name)
    if hinge:
        aperture=max(tell*.70,opened)
        if clip=='fold':
            aperture=.9*tell+.08*hit
        return tuple(v*aperture for v in hinge),(0,0,0)
    # The existing tell furnishes each body plan's asymmetric ready pose.
    load=(cue[0],cue[2],-cue[1])
    attack=clip.startswith('attack_') or clip=='counter'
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

    def lift(self, bones):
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
        return max(0.,self.floor-lowest)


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
                bone.rotation_mode='XYZ'
                bone.rotation_euler=tuple(map(radians,angles))
                bone.location=offset
                bone.keyframe_insert('rotation_euler',frame=frame,group=bone.name)
                if (slug,bone.name) in SLIDES:
                    bone.keyframe_insert('location',frame=frame,group=bone.name)
            if floor:
                root.location.y+=floor.lift(bones)
            root.keyframe_insert('location',frame=frame,group=root.name)
        track=rig.animation_data.nla_tracks.new()
        track.name=clip
        track.strips.new(clip,0,action)
        track.mute=True
        rig.animation_data.action=None
