"""Bake joint-local attack hooks against the indexed surfaces in the final GLBs."""
import argparse
import json
import math
from pathlib import Path
import struct
import sys

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from library.attack_design import ASSIGNMENT, BANKS, PATTERNS
from library.combat_motion import PROFILES
from library.roster import all_assets

# Casting and weak points on elaborate multi-part joint groups target a
# particular height and lateral position within the weighted group's bounds.
# Others use the foremost surface for projectiles and the distal end for melee.
LANDMARKS = {
    ('shutter_saint','Root'): (.50,.65),
    ('last_visitor','Pendulum'): (.5,.18),
    ('choir_clam','choir'): (.50,.80),
    ('font_hydra','neck2'): (.5,.91),
    ('organ_votary','PipeBank'): (.36,.91),
    ('glass_lecturer','Forearm.R'): (.5,.89),
    ('flue_keeper','Forearm.L'): (.80,.84),
    ('vesper_astronomer','Forearm.L'): (.67,.92),
    ('lamp_medusa','emitter.L'): (.15,.73),
    ('lamp_medusa','emitter.R'): (.85,.73),
    ('ambulance_star','body'): (.50,.82),
    ('marrow_notary','Root'): (.50,.55),
}

class Skin:
    def __init__(self, path):
        raw = path.read_bytes()
        size = struct.unpack_from('<I', raw, 12)[0]
        doc = json.loads(raw[20:20+size])
        binary = memoryview(raw)[28+size:]
        def array(index):
            a = doc['accessors'][index]
            v = doc['bufferViews'][a['bufferView']]
            n = {'SCALAR':1, 'VEC3':3, 'VEC4':4, 'MAT4':16}[a['type']]
            dtype = np.dtype({5121:'u1', 5123:'<u2', 5125:'<u4', 5126:'<f4'}[a['componentType']])
            return np.ndarray((a['count'],n), dtype=dtype, buffer=binary,
                              offset=v.get('byteOffset',0)+a.get('byteOffset',0),
                              strides=(v.get('byteStride',n*dtype.itemsize),dtype.itemsize))
        self.injury = doc['asset'].get('extras',{}).get('injuryMotion')
        skin = doc['skins'][0]
        self.names = [doc['nodes'][i]['name'] for i in skin['joints']]
        self.inverse = array(skin['inverseBindMatrices']).astype(float).reshape(-1,4,4).transpose(0,2,1)
        prim = doc['meshes'][0]['primitives'][0]
        attrs = prim['attributes']
        self.verts = array(attrs['POSITION']).astype(float)
        self.triangles = array(prim['indices']).reshape(-1,3)
        weights = array(attrs['WEIGHTS_0'])
        dominant = weights.argmax(axis=1)
        self.joint = array(attrs['JOINTS_0'])[np.arange(len(dominant)),dominant]
        self.clips = {clip['name']:clip for clip in doc.get('animations', [])}
        self.nodes = doc['nodes']
        self.node_ids = skin['joints']
        self.parent = {child:i for i,n in enumerate(self.nodes) for child in n.get('children',[])}
        self.array = array

    def duration_frames(self, clip):
        samplers = self.clips[clip]['samplers']
        return round(max(float(self.array(s['input'])[-1,0]) for s in samplers)*30)

    def pose_point(self, clip, frame, socket):
        # The exported channels are baked, linear translations and rotations.
        # Nlerp coincides with the stored rotations at the authored key frames.
        values = {}
        anim = self.clips[clip]
        for c in anim['channels']:
            samp = anim['samplers'][c['sampler']]
            keys = self.array(samp['input'])[:,0]
            samples = self.array(samp['output'])
            t = frame/30
            j = min(len(keys)-1,int(np.searchsorted(keys,t)))
            k = max(j-1,0)
            u = np.clip((t-keys[k])/(keys[j]-keys[k]),0.,1.) if j!=k else 0.
            a,b = samples[k],samples[j]
            prop = c['target']['path']
            if prop == 'rotation' and np.dot(a,b)<0:
                b = -b
            values[c['target']['node'],prop] = (1-u)*a+u*b
        i = self.node_ids[self.names.index(socket['joint'])]
        point = np.array(socket['offsetM'])
        while True:
            node = self.nodes[i]
            def value(prop,default):
                return np.asarray(values.get((i,prop),node.get(prop,default)),dtype=float)
            if 'matrix' in node:
                matrix = np.asarray(node['matrix']).reshape(4,4).T
                point = (matrix @ [*point,1.])[:3]
            else:
                point = point*value('scale',[1,1,1])
                q = value('rotation',[0,0,0,1])
                q /= np.linalg.norm(q)
                point += 2*np.cross(q[:3],np.cross(q[:3],point)+q[3]*point)
                point += value('translation',[0,0,0])
            if i not in self.parent:
                return point
            i = self.parent[i]

    def guard_axis(self,clip,frame0,frame1,weapon):
        travel = (self.pose_point(clip,frame1,weapon)-self.pose_point(clip,frame0,weapon))[:2]
        axis = np.array([-travel[1], travel[0]])
        if np.linalg.norm(axis) < .02:
            return [1.,0.,0.]
        axis /= np.linalg.norm(axis)
        if axis[0]<0:
            axis = -axis
        return [round(float(v),5) for v in axis]+[0.]

    def socket(self, slug, joint, mode):
        i = self.names.index(joint)
        faces = self.triangles[(self.joint[self.triangles] == i).all(axis=1)]
        if not len(faces):
            raise ValueError(f'{slug}: joint {joint} has no weighted surface')
        tris = self.verts[faces]
        centers = tris.mean(axis=1)
        lo, hi = tris.min(axis=(0,1)), tris.max(axis=(0,1))
        xy = LANDMARKS.get((slug,joint))
        if xy is None and mode == 'weak':
            xy = (.5,.55)
        if xy is not None:
            # Intersect the outer front surface with an orthographic ray
            # through the anatomical landmark, including sloping triangles.
            aim = lo[:2] + np.asarray(xy) * (hi-lo)[:2]
            a, b, c = tris[:,0], tris[:,1]-tris[:,0], tris[:,2]-tris[:,0]
            delta = aim - a[:,:2]
            det = b[:,0]*c[:,1] - b[:,1]*c[:,0]
            valid = np.abs(det) > 1e-10
            s = np.zeros(len(tris))
            t = np.zeros(len(tris))
            s[valid] = (delta[:,0]*c[:,1]-delta[:,1]*c[:,0])[valid] / det[valid]
            t[valid] = (b[:,0]*delta[:,1]-b[:,1]*delta[:,0])[valid] / det[valid]
            hit = valid & (s >= 0) & (t >= 0) & (s+t <= 1)
            if hit.any():
                z = (a[:,2]+s*b[:,2]+t*c[:,2])[hit].max()
                point = np.array([*aim,z])
            else:
                # Hollow sockets can project into empty space. Snap to an
                # actual face on the near rim of that particular joint.
                point = centers[np.argmin(np.linalg.norm(centers[:,:2]-aim,axis=1)+.12*(hi[2]-centers[:,2]))]
        elif mode == 'distal':
            pivot = np.linalg.inv(self.inverse[i])[:3,3]
            point = centers[np.argmax(np.linalg.norm(centers-pivot,axis=1))]
        else:
            point = centers[np.argmax(centers[:,2])]
        local = self.inverse[i] @ [*point,1.]
        return {'joint':joint, 'offsetM':[round(float(v),5) for v in local[:3]]}


def cue(frame, fx, socket):
    return {'frame':frame, 'fx':fx, 'socket':socket}


def actor(slug, model):
    p = PROFILES[slug]
    skin = Skin(ROOT / model)
    ranged = p.attack == 'volley'
    tackle = p.attack == 'tackle'
    guard = not (ranged or tackle)
    clip = 'attack_' + p.attack
    needed = {clip, 'stagger','counter',p.movement}
    if not needed <= skin.clips.keys():
        raise ValueError(f'{slug} missing animation(s): {needed - skin.clips.keys()}')
    sockets = {'weapon':skin.socket(slug,p.weapon,'front' if ranged or tackle else 'distal'),
               'weakpoint':skin.socket(slug,p.weak,'weak')}
    tell = 'tell_guard' if guard else ('tell_volley' if ranged else 'tell_dodge')
    events = [cue(0,tell,'weapon')]
    counter = {'clip':'counter','tellFrames':[0,15],'activeFrames':[20,22],
               'recoveryFrames':[24,36],'events':[cue(0,tell,'weapon')]}
    attack = {'clip':clip, 'tellFrames':[0,24], 'activeFrames':[28,32],
              'recoveryFrames':[33,48], 'events':events}
    if ranged:
        joints = BANKS.get(slug,(p.weapon,)*3)
        for bank, joint in zip(('left','middle','right'),joints):
            sockets[bank] = skin.socket(slug,joint,'front')
        counter.update(response='intercept_and_return',pattern='single_note',aimLockFrame=0)
        counter['events'].append(cue(20,'weapon_release','middle'))
        pattern_id = ASSIGNMENT[slug]
        attack.update(response='intercept_and_return',pattern=pattern_id,aimLockFrame=0)
        # One release flash per fixture and per wave, even if several bolts
        # leave the same physical emitter on the same frame.
        releases = set()
        for shot in PATTERNS[pattern_id]['shots']:
            releases.add((28+shot['delayFrames'],joints[('left','middle','right').index(shot['source'])]))
        for frame, joint in sorted(releases):
            bank = ('left','middle','right')[joints.index(joint)]
            events.append(cue(frame,'weapon_release',bank))
    elif tackle:
        for action,frame in ((attack,28),(counter,20)):
            action.update(response='evade_sideways',dodgeAxis=[1,0,0],sweptRadiusM=.25)
            action['events'].append({**cue(frame,'tackle_dust','weapon'),'projectToFloor':True})
    else:
        for action,start,hit in ((attack,24,28),(counter,15,20)):
            axis = skin.guard_axis(action['clip'],start,hit,sockets['weapon'])
            action.update(response='directional_guard',guardAxis=axis)
            action['events'].append(cue(hit,'melee_arc','weapon'))
    if slug=='bridle_hound':
        # Alternate the full-body rush with a deflectable snap of the muzzle.
        counter.pop('dodgeAxis')
        counter.pop('sweptRadiusM')
        counter.update(response='directional_guard',guardAxis=skin.guard_axis('counter',15,20,sockets['weapon']),
                       events=[cue(0,'tell_guard','weapon'),cue(20,'melee_arc','weapon')])
    if not skin.injury:
        raise ValueError(f'{slug}: run build_injury_motion.py before baking combat sockets')
    for name, action in (('attack',attack),('counter',counter)):
        hurt='rupture_'+name
        action['injuryClip']=hurt
        assert skin.duration_frames(hurt)==skin.duration_frames(action['clip'])
        if action['response']=='directional_guard':
            start, hit=action['tellFrames'][1],action['activeFrames'][0]
            def travel(clip):
                return skin.pose_point(clip,hit,sockets['weapon'])-skin.pose_point(clip,start,sockets['weapon'])
            base,torn=travel(action['clip']),travel(hurt)
            axes=[]
            for mix in (0.,.32,.68,1.):
                delta=base*(1-mix)+torn*mix
                axis=np.array([-delta[1],delta[0]])
                axis=axis/np.linalg.norm(axis) if np.linalg.norm(axis)>=.02 else np.array([1.,0.])
                if axis[0]<0:axis=-axis
                axes.append([round(float(v),5) for v in axis]+[0.])
            action['guardAxisByInjuryStage']=axes
    movement = {'clip':p.movement,'activeFrames':[12,18],
                'events':[cue(6,'dodge_wake','weapon')] if p.movement=='dodge' else []}
    data = {
        'asset': model, 'sockets':sockets, 'attack':attack, 'movement':movement,
        'injuryMotion':{'physiology':skin.injury['physiology'],'joints':skin.injury['muscleRoles'],
                        'idle':'rupture_idle','advance':'rupture_advance','stageBlend':[0,.32,.68,1]},
        'stagger':{'clip':'stagger','weakpointFrames':[8,24], 'holdFrameOnIntercept':12,
                   'riposteHoldSeconds':1.1,'weakpointRadiusM':.10,
                   'events':[cue(4,'stagger_break','weakpoint'),cue(8,'counter_open','weakpoint')]},
        'counter':counter,
    }
    for state in ('attack','counter','movement','stagger'):
        action=data[state]
        maximum=skin.duration_frames(action['clip'])
        assert maximum == {'attack':48,'counter':36,'stagger':36,'movement':30}[state], (slug,state,maximum)
        for key,v in action.items():
            if key.endswith('Frames'):
                assert 0 <= v[0] <= v[1] <= maximum, (slug,state,key)
        frames=[e['frame'] for e in action['events']]
        assert frames == sorted(frames) and all(0 <= f <= maximum for f in frames)
        assert all(e['socket'] in sockets for e in action['events'])
        if 'pattern' in action:
            assert action['tellFrames'][0] <= action['aimLockFrame'] <= action['tellFrames'][1]
            first, last = action['activeFrames']
            for shot in PATTERNS[action['pattern']]['shots']:
                assert first <= first+shot['delayFrames'] <= last and shot['source'] in sockets
                assert shot['flightSeconds'] > 0
        if 'holdFrameOnIntercept' in action:
            start,end = action['weakpointFrames']
            assert start <= action['holdFrameOnIntercept'] <= end and action['riposteHoldSeconds'] > 0
    return data


def build():
    enemies = {slug:r['file'] for slug,r in all_assets().items() if r['role'] in ('beast','denizen','apparition')}
    assert PROFILES.keys() == enemies.keys()
    assert ASSIGNMENT.keys() == {slug for slug,p in PROFILES.items() if p.attack == 'volley'}
    shots = {
        'catch': {'fx':'bolt_catch','radiusM':.10,'interceptable':True},
        'hazard':{'fx':'bolt_hazard','radiusM':.11,'interceptable':False},
        'return':{'fx':'bolt_return','radiusM':.09,'speedMps':8.,'interceptable':False},
    }
    for pattern in PATTERNS.values():
        assert sum(p['projectile']=='catch' for p in pattern['shots']) == 1
        for shot in pattern['shots']:
            clearance = math.dist(shot['targetOffsetM'],pattern['safeOffsetM']) - shots[shot['projectile']]['radiusM']
            if clearance < .18: # 13 cm tracked torso plus 5 cm lane clearance.
                raise ValueError(f'{shot} leaves only {clearance:.3f} m clearance')
            # Rays from the outer emitters can brush a player before or after
            # reaching the aim plane. Audit a continuous lean at minimum range.
            sx,sy=pattern['safeOffsetM']
            tx,ty=shot['targetOffsetM']
            delay=shot['delayFrames']/30
            duration=shot['flightSeconds']
            for ox in (-.45,.45):
                for oy in (-1.,1.):
                    for tick in range(math.ceil((delay+duration+.45)*90)):
                        t=tick/90
                        f=(t-delay)/duration
                        if f<0:continue
                        ease=min(t/.44,1.)
                        ease=ease*ease*(3-2*ease)
                        player=(sx*ease,sy*ease,0)
                        bolt=(ox+(tx-ox)*f,oy+(ty-oy)*f,1.5*(1-f))
                        if math.dist(player,bolt)<.14+shots[shot['projectile']]['radiusM']:
                            raise ValueError(f'{shot} obstructs the moving dodge lane')
    data = {
        'version':1,'fps':30,'space':'glTF metres; enemy +Z forward, +Y up',
        'minCastRangeM':1.5,'maxCastRangeM':4.,'projectiles':shots,
        'patterns':PATTERNS,'interactions':{'intercept':'intercept_spark','returnHit':'weakpoint_hit'},
        'actors':{slug:actor(slug,model) for slug,model in sorted(enemies.items())},
    }
    used = {s['fx'] for s in shots.values()} | set(data['interactions'].values())
    for r in data['actors'].values():
        for key in ('attack','counter','movement','stagger'):
            used.update(e['fx'] for e in r[key]['events'])
    effects = json.loads((ROOT/'effects/combat.json').read_text())
    assert used <= effects['presets'].keys(), used - effects['presets'].keys()
    return data


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check',action='store_true')
    args=parser.parse_args()
    data=build()
    path=ROOT/'combat/attacks.json'
    body=json.dumps(data,indent=2,allow_nan=False)+'\n'
    if args.check:
        if not path.is_file() or path.read_text()!=body:
            raise SystemExit('Rebuild combat/attacks.json using tools/build_attacks.py')
    else:
        path.parent.mkdir(exist_ok=True)
        path.write_text(body)
    print(f"{len(data['actors'])} combatants; {len(data['patterns'])} lane patterns")

if __name__ == '__main__':
    main()
