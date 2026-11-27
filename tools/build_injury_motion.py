"""Author glTF injury takes against each enemy's actual bone hierarchy and combat socket."""
import copy
import hashlib
import json
import struct

import numpy as np

from build_attacks import ROOT, Skin
from cook_dungeon_motion import bake
from cook_injury_anatomy import CAST
from library.combat_motion import LIDS, PROFILES, SLIDES
from library.roster import all_assets

# Each style chooses the part bearing weight, the axis of the gait recoil, and
# the axis on which the exposed organ uncocks. Axes are bone-local rotations.
STYLES = {
    'rib bellows': ((.85,.1,.30), (1,.14,.12), 22, 49),
    'thoracic hinge': ((.2,.28,1), (.34,.30,.94), 31, 55),
    'split jaw': ((.8,.15,.50), (1,.36,.12), 28, 48),
    'inverted carapace': ((.10,.25,1), (.21,.74,.64), 32, 59),
    'torn sail': ((.12,.37,.92), (.11,.41,.9), 37, 68),
    'visceral whip': ((.24,1,.16), (.18,.92,.46), 34, 65),
    'inverted mantle': ((.32,.21,.90), (.74,.44,.38), 24, 46),
    'split casing': ((.91,.16,.38), (.18,.42,.89), 20, 51),
}
REMOVABLE={slug:part for slug,part,_ in (line.split() for line in CAST.strip().splitlines())}

def identify(slug, names):
    nameset = set(names)
    if any('wing' in n.lower() for n in names) or slug in ('chasuble_ray','last_visitor','lantern_garpike'): return 'torn sail'
    if any(n.startswith(('leg1.','Shin0.','RootLeg')) for n in names): return 'inverted carapace'
    if 'fore.L' in nameset: return 'split jaw'
    if any(n.startswith(('segment','car1','tail','ribbon','tentacle','neck')) for n in names): return 'visceral whip'
    if 'Hips' in nameset:
        return 'rib bellows' if PROFILES[slug].attack in ('volley','tackle','crush') else 'thoracic hinge'
    if any(n.lower().startswith(('lens','hood','valve','shell','shutter')) for n in names): return 'inverted mantle'
    return 'split casing'

def multiply(a,b):
    return np.r_[a[3]*b[:3] + b[3]*a[:3] + np.cross(a[:3],b[:3]), a[3]*b[3]-np.dot(a[:3],b[:3])]

def rotor(axis, degrees):
    angle=np.deg2rad(degrees)*.5
    return np.r_[np.asarray(axis)*np.sin(angle)/np.linalg.norm(axis),np.cos(angle)]

def pose(track, f, fallback):
    if track is None: return np.array(fallback,dtype=float)
    times, samples, step=track
    t=f/30
    hi=min(len(times)-1,np.searchsorted(times,t,side='right'))
    lo=max(0,hi-1)
    if step or times[hi]<=t: return samples[hi] if times[hi]<=t else samples[lo]
    w=(t-times[lo])/(times[hi]-times[lo]) if hi!=lo else 0.
    a,b=samples[lo],samples[hi]
    if np.dot(a,b)<0: b=-b
    q=a+(b-a)*w
    return q/np.linalg.norm(q)

def mutators(skin,slug):
    names=skin.names
    profile=PROFILES[slug]
    style=identify(slug,names)
    guide=next((n for n in ('Chest','body','Body','Hips','Root','Masonry') if n in names),names[0])
    salt=hashlib.blake2b(slug.encode(),digest_size=4).digest()
    # The damaged structure must match the part that can separate in the GLB.
    # When that same joint attacks, the eversion already provides its recoil.
    support=REMOVABLE[slug]
    roles={} if slug=='widows_oculus' else {guide:['core']}
    if support!=profile.weapon: roles.setdefault(support,[]).append('drag')
    roles.setdefault(profile.weapon,[]).append('organ')
    if profile.weak not in roles: roles[profile.weak]=['vent']
    if slug=='bridle_hound':
        roles={'body':['core'],'fore.R':['drag'],'head':['vent'],'mandible':['organ']}
    elif slug=='choir_clam':
        roles={'body':['core'],'valve2':['drag'],'valve1':['organ'],'choir':['vent']}
    return style,roles,salt

def ground_wounded_take(skin, source, wounded, body, accessor):
    """Keep the original paw/deck contact or airborne clearance after injury posing."""
    vertices=np.c_[skin.verts,np.ones(len(skin.verts))]
    def lowest(clip):
        poses=bake(skin,clip,False)
        heights=np.einsum('fvj,vj->fv',poses[:,skin.joint,1,:],vertices)
        return heights.min(axis=1)
    correction=lowest(source)-lowest(wounded['name'])
    frames=np.arange(len(correction))
    target={'node':skin.node_ids[skin.names.index(body)],'path':'translation'}
    channel=next((c for c in wounded['channels'] if c['target']==target),None)
    # The exported armatures have identity object transforms; glTF local Y is up.
    if channel is None:
        rest=skin.nodes[target['node']].get('translation',[0,0,0])
        positions=np.tile(np.asarray(rest,dtype=float),(len(frames),1))
        channel={'target':target}
        wounded['channels'].append(channel)
    else:
        sampler=wounded['samplers'][channel['sampler']]
        times=skin.array(sampler['input']).ravel()
        positions=np.column_stack([np.interp(frames/30,times,axis)
                                   for axis in skin.array(sampler['output']).T])
    positions[:,1]+=correction
    channel['sampler']=len(wounded['samplers'])
    wounded['samplers'].append({'input':accessor(frames/30,'SCALAR',True),
                               'output':accessor(positions,'VEC3'),'interpolation':'LINEAR'})


def author(asset,slug):
    src=asset.read_bytes()
    size=struct.unpack_from('<I',src,12)[0]
    doc=json.loads(src[20:20+size])
    skin=Skin(asset)
    meta=doc['asset'].setdefault('extras',{})
    saved=meta.pop('injuryMotion',None)
    blob=bytearray(src[28+size:28+size+doc['buffers'][0]['byteLength']])
    if saved:
        for k in ('animations','accessors','bufferViews'):del doc[k][saved['original'][k]:]
        del blob[saved['original']['bytes']:]
    original={k:len(doc[k]) for k in ('animations','accessors','bufferViews')}
    original['bytes']=len(blob)
    generated={}
    def accessor(values,kind,frame_times=False):
        while len(blob)%4:blob.append(0)
        start=len(blob)
        arr=np.asarray(values,dtype='<f4')
        blob.extend(arr.tobytes())
        view=len(doc['bufferViews'])
        doc['bufferViews'].append({'buffer':0,'byteOffset':start,'byteLength':arr.nbytes})
        acc={'bufferView':view,'componentType':5126,'count':len(arr),'type':kind}
        if frame_times:acc.update(min=[float(arr[0])],max=[float(arr[-1])])
        doc['accessors'].append(acc)
        index=len(doc['accessors'])-1
        generated[index]=arr.reshape(-1,1) if kind=='SCALAR' else arr
        return index
    style,roles,seed=mutators(skin,slug)
    core_axis,organ_axis,gait_deg,release_deg=STYLES[style]
    mirror=-1 if seed[1]%2 else 1
    scale=.80+.38*seed[2]/255
    degree=gait_deg*scale
    fps=30
    for take,source in [('idle','vigil' if slug=='warden' else 'idle'),
                        ('advance','procession' if slug=='warden' else 'advance'),
                        ('attack','attack_'+PROFILES[slug].attack),('counter','counter')]:
        action=copy.deepcopy(skin.clips[source])
        action['name']='rupture_'+take
        limit=skin.duration_frames(source)
        attack=take in ('attack','counter')
        release=20 if take=='counter' else 28
        keys=sorted(set(range(0,limit+1,3))|{limit}|({release-3,release,release+2} if attack else set()))
        times=accessor(np.array(keys)/fps,'SCALAR',True)
        for joint,functions in roles.items():
            node=skin.node_ids[skin.names.index(joint)]
            if (slug,joint) in SLIDES:
                # A damaged slide has a shorter stroke inside its guide. Keep
                # the intact bone rotation and bind offset at every injury stage.
                channel=next((c for c in action['channels'] if c['target']=={'node':node,'path':'translation'}),None)
                if channel is not None:
                    sampler=action['samplers'][channel['sampler']]
                    positions=skin.array(sampler['output']).copy()
                    rest=skin.nodes[node].get('translation',[0,0,0])[1]
                    positions[:,1]=rest+.68*(positions[:,1]-rest)
                    channel['sampler']=len(action['samplers'])
                    action['samplers'].append({**sampler,'output':accessor(positions,'VEC3')})
                continue
            dest=next((c for c in action['channels'] if c['target']=={'node':node,'path':'rotation'}),None)
            track=None
            if dest is not None:
                samp=action['samplers'][dest['sampler']]
                track=(skin.array(samp['input']).ravel(),skin.array(samp['output']),samp.get('interpolation')=='STEP')
            else:
                dest={'target':{'node':node,'path':'rotation'}}
                action['channels'].append(dest)
            rotations=[]
            for f in keys:
                q=pose(track,f,skin.nodes[node].get('rotation',[0,0,0,1]))
                if attack:
                    # Held draw, fast eversion at the existing contact, followed by
                    # a second shorter shudder in recovery. Ends on the idle kink.
                    pull=np.interp(f,[0,release*.52,release-3,release,release+2,limit-6,limit],
                                    [.16,.54,.97,-1.0,-.76,.38,.16])
                    support=np.interp(f,[0,release-3,release+2,limit],[.34,1,.42,.34])
                else:
                    phase=2*np.pi*f/limit
                    pulse=.5-.5*np.cos(phase)
                    accent=(.5-.5*np.cos(phase*2+.55))**3
                    # The long drag and short weight catch distinguish a gait
                    # from contraction while holding still.
                    support=(.32+.67*pulse**.6) if take=='advance' else (.23+.22*pulse)
                    pull=.24+.33*accent+(.35 if take=='advance' else .12)*np.sin(phase)
                for role in functions:
                    if role=='core': axis,angle=core_axis,mirror*degree*(.28+support*.48)
                    elif role=='drag': axis,angle=(.68,.13,mirror*.72),degree*(.6+support*.9)
                    elif role=='vent': axis,angle=(.72,mirror*.42,.3),-degree*(.18+.54*pull)
                    else: axis,angle=organ_axis,mirror*(release_deg if attack else degree)*pull
                    # The eversion travels out of the host. Keep the muzzle below
                    # its upper bar and the rear valve behind the exposed choir.
                    if slug=='bridle_hound' and joint=='mandible':
                        axis,angle=(1,.08,-.13),12+14*(1-pull)
                    elif slug=='choir_clam' and joint=='valve1':
                        axis,angle=(1,0,0),5+9*(1-pull)
                    elif slug=='choir_clam' and joint=='valve2':
                        axis,angle=(1,0,0),-6-14*support
                    elif joint in LIDS.get(slug,{}):
                        # A damaged shutter shivers along the original hinge.
                        # The fixed housing retains its mounting orientation.
                        axis=LIDS[slug][joint]
                        angle=4+8*(1-pull) if role=='organ' else 4+10*support
                    q=multiply(q,rotor(axis,angle))
                q=q/np.linalg.norm(q)
                if rotations and np.dot(rotations[-1],q)<0:q=-q
                rotations.append(q)
            dest['sampler']=len(action['samplers'])
            action['samplers'].append({'input':times,'output':accessor(rotations,'VEC4'),'interpolation':'LINEAR'})
        doc['animations'].append(action)
        if slug!='widows_oculus':
            # Evaluate the newly written glTF channels with the native cooker's
            # 30 Hz sampler before finalising the portable binary.
            posed=copy.copy(skin)
            posed.clips={**skin.clips,action['name']:action}
            posed.array=lambda index: generated[index] if index in generated else skin.array(index)
            joints=set(skin.node_ids)
            root=next(name for name,node in zip(skin.names,skin.node_ids) if skin.parent.get(node) not in joints)
            ground_wounded_take(posed,source,action,root,accessor)
    meta['injuryMotion']={'original':original,'physiology':style,'muscleRoles':roles}
    doc['buffers'][0]['byteLength']=len(blob)
    data=json.dumps(doc,separators=(',',':'),ensure_ascii=False).encode()
    data+=b' '*(-len(data)%4);blob+=b'\0'*(-len(blob)%4)
    asset.write_bytes(struct.pack('<4sIII4s',b'glTF',2,28+len(data)+len(blob),len(data),b'JSON')+
                      data+struct.pack('<I4s',len(blob),b'BIN\0')+blob)

if __name__=='__main__':
    for slug,row in all_assets().items():
        if slug in PROFILES:author(ROOT/row['file'],slug)
    print(f'Authored four injury takes for {len(PROFILES)} rigs')
