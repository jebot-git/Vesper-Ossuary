"""Build the player action handoff from the final GLBs and the two effect packs."""
import argparse
import json
from math import cos, dist, radians, sin
from pathlib import Path
import struct
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))
from library.player_attacks import CASTS, COUNTER_MARKS, MARK_DIRECTIONS, MELEE, STROKES
from library.melee import RECIPES as MELEE_RECIPES
from library.equipment_selection import RIFLES, POLEARMS
from library.final_pistols import FINAL_PISTOLS, PISTOL_DIR, fitted_contacts, pistol_manifest
from library.roster import all_assets
from library.weapon_profiles import profiles, playable
from library.weapon_motion import BREECH_FRAMES, MELEE_KEYS, RANGED_KEYS

FPS = 30
DURATIONS = {name:beats[-1][0] for name,beats in (MELEE_KEYS | RANGED_KEYS).items()}


def fx(preset, pack='player'):
    return {'pack':pack,'preset':preset}


def event(source, socket, preset, frame=None):
    data = {'on':source, 'socket':socket, 'effect':fx(preset)}
    if frame is not None:
        data['frame']=frame
    return data


def action(clip, trigger, events, **values):
    return {'clip':clip,'durationFrames':DURATIONS[clip], 'trigger':trigger,
            'events':events, **values}


def melee_actions(style):
    trail = STROKES[style][2]
    return {
        'strike':action('strike','tracked_stroke',
            [event('stroke_qualified','strikeFace',trail)], intent='guard_pressure',
            contact='swept_strike_disk', accentFrame=6),
        'guard':action('guard_impact','confirmed_directional_block',
            [event('block_confirmed','contact','player_parry')], contact='swept_guard_segment',
            accentFrame=2),
        'counter':action('counter','tracked_stroke_in_opening',
            [event('stroke_qualified','strikeFace',trail),event('counter_hit','contact','player_counter')],
            intent='directional_opening', contact='swept_strike_disk', accentFrame=7, marks=COUNTER_MARKS[style])
    }


PISTOL_SPIN_COCK = {'pilgrims_compass', 'baroness_glass', 'borrowed_minute'}


def feeding(slug, family, profile=None, final=None):
    if family == 'pistol':
        capacity = final['capacity'] if final else 6
        spin = slug in PISTOL_SPIN_COCK
        radius = final['r_chamber_m'] if final else (profile or {}).get('chamberRadius', 0.017)
        return {'capacity': capacity, 'working': 'hammer', 'spinCock': spin, 'chamberRadius': round(float(radius), 4)}
    if slug in RIFLES:
        capacity={'comet_brood':4,'dolmen_oracle':5,'chimes_of_ice':6,
                  'triune_obelisk':8,'abbey_positive':10,'rook_of_frost':12}[slug]
        return {'capacity':capacity,'working':'lever','spinCock':False}
    if family == 'rifle':
        pump = slug in {'abbey_positive','fog_horn','ossicle_hive','witness_spindle'}
        return {'capacity': 5 if pump else 4, 'working': 'pump' if pump else 'lever', 'spinCock': False}
    return {'capacity': 1, 'working': 'string' if family == 'crossbow' else 'breech', 'spinCock': False}


def ranged_actions(family):
    projectile, flash, _, _ = CASTS[family]
    actions = {
        'fire':action('fire','trigger_edge_ready',
            [event('clip_frame','returnSocket',flash,3)], releaseFrame=3,
            projectile=projectile, next='uncocked'),
        'intercept':action('intercept','confirmed_marked_bolt_crossing',
            [event('bolt_caught','interceptDisk','player_catch')], accentFrame=2,
            contact='swept_intercept_disk', carryFrames=[6,12]),
        'riposte':action('riposte','trigger_edge_charged',
            [event('clip_frame','returnSocket',flash,4)], releaseFrame=4,
            projectile='return', next='ready'),
        'rearm':action('rearm','working_cycled_with_round_available',
            [event('clip_frame','grip','player_rearm',18)], seatFrame=18, pullM={'crossbow':.16,'pistol':.07,'rifle':.10,'relic':.10}[family], next='ready')
    }
    if family == 'pistol':
        actions['breach'] = {'clip':'breech_open','durationFrames':BREECH_FRAMES,
                             'trigger':'offhand_trigger_drag','events':[],
                             'playback':'scrub_reverse_to_close'}
    return actions


def inspect_glb(path, expected, actions):
    raw=path.read_bytes()
    size=struct.unpack_from('<I',raw,12)[0]
    doc=json.loads(raw[20:20+size])
    assert doc['meshes'][0]['extras']['vesperCombat']==expected,(path,'grip profile drift')
    assert len(doc.get('skins',[]))==1,(path,'missing player skin')
    clips={clip['name']:clip for clip in doc['animations']}
    assert set(clips)=={a['clip'] for a in actions.values()},(path,clips.keys())
    for a in actions.values():
        clip=clips[a['clip']]
        samplers=[doc['accessors'][s['input']] for s in clip['samplers']]
        start=min(s['min'][0] for s in samplers)
        end=max(s['max'][0] for s in samplers)
        assert abs(start)<1e-5 and abs(FPS*end-a['durationFrames'])<.01,(path,a['clip'],start,end)
        assert clip['channels'],(path,'empty action',a['clip'])
    return doc['meshes'][0]['extras']['vesperCombat']


def melee_mount(pitch, hold, left=False):
    """glTF quaternion from the authored rest mesh to the controller aim frame."""
    a=radians(pitch)
    if hold=="axial":
        return None
    if hold in ("positive edge","negative edge","shield face"):
        # A quarter turn brings a lateral blade or hammer cheek forward.
        # A half turn carries a rear-mounted shield plate in front of the hand.
        half=radians({"positive edge":90,"negative edge":-90,"shield face":180}[hold])/2
        q=(0,cos(a)*sin(half),-sin(a)*sin(half),cos(half))
    else:
        # The bar runs along local X in the mesh. Turn it across the curled
        # fingers (controller Y). Its working end projects through the
        # knuckles, or down from the little finger on the reverse sickle.
        tilt={"knuckle bar":-90,"reverse bar":90,"shield bar":180}[hold]
        x=(a+radians(tilt))/2
        roll=90 if left else -90
        if hold=="reverse bar":
            roll=-90
        elif hold=="shield bar":
            roll=-roll
        z=radians(roll)/2
        # Rz * Rx. Mirror the roll for the left glove so wide fittings sit
        # outside the wrist. Keep the reversed sickle below either fist.
        q=(cos(z)*sin(x),sin(z)*sin(x),sin(z)*cos(x),cos(z)*cos(x))
    return [round(v,8) for v in q]


def build():
    enemy=json.loads((ROOT/'combat/attacks.json').read_text())
    effect_packs={p:json.loads((ROOT/'effects'/f'{p}.json').read_text())['presets'] for p in ('combat','player')}
    projectiles={name:{'speedMps':speed,'radiusM':radius,'maxRangeM':4.,'effect':fx('player_shot')}
                 for name,_,speed,radius in CASTS.values()}
    returned=enemy['projectiles']['return']
    projectiles['return']={'speedMps':returned['speedMps'],'radiusM':returned['radiusM'],
                           'maxRangeM':enemy['maxCastRangeM'],'effect':fx(returned['fx'],'combat'),
                           'hitEffect':fx(enemy['interactions']['returnHit'],'combat')}
    hold_frame=12
    for actor in enemy['actors'].values():
        begin,end=actor['stagger']['weakpointFrames']
        assert begin<=hold_frame<=end
    mark_effects={mark:fx('player_mark_inward' if mark=='inward' else 'player_mark_direction')
                  for mark in MARK_DIRECTIONS}
    for sequence in COUNTER_MARKS.values():
        for mark in sequence:
            assert abs(dist(MARK_DIRECTIONS[mark],[0,0,0])-1)<.001
            effect=mark_effects[mark]
            assert effect['preset'] in effect_packs[effect['pack']],(mark,effect)
    design=profiles()
    pistols=pistol_manifest()
    lineup_models=json.loads((PISTOL_DIR.parent/'roster.json').read_text())['models']
    weapons={}
    mounts={make.__name__:(pitch,hold) for _,make,pitch,hold in MELEE_RECIPES}
    for slug,asset in sorted(all_assets().items()):
        role=asset['role']
        if role not in ('melee','ranged'):
            continue
        profile=design[slug]
        if role=='melee':
            name,style=MELEE[slug]
            actions=melee_actions(style)
            technique={'name':name,'stroke':style}
        else:
            family=profile['family']
            actions=ranged_actions(family)
            technique={'cast':CASTS[family][0]}
        sockets=inspect_glb(ROOT/asset['file'],profile,actions)
        assert sockets['grip']==[0,0,0]
        if role=='melee':
            assert dist(*sockets['guardSegment'])>.015 and sockets['strikeFace']['radius']>0
        else:
            assert sockets['interceptDisk']['radius']>0
            assert dist(sockets['returnSocket']['direction'],[0,0,0])>.999
        for a in actions.values():
            if 'projectile' in a:
                assert a['projectile'] in projectiles
            for e in a['events']:
                assert e['socket']=='contact' or e['socket'] in sockets
                assert e['effect']['preset'] in effect_packs[e['effect']['pack']]
                if e['on']=='clip_frame':
                    assert 0<=e['frame']<=a['durationFrames']
        weapons[slug]={'asset':asset['file'],'role':role,'family':profile['family'],
                       'available':playable(slug,profile),
                       'gripStyle':profile['gripStyle'],'technique':technique,
                       'contacts':{k:v for k,v in sockets.items() if k in
                                   ('grip','supportGrip','strikeFace','guardSegment','returnSocket','interceptDisk',
                                    'loadWindow','glyphMount','leverGrip')},
                       'actions':actions}
        if role == 'ranged':
            final_slug = FINAL_PISTOLS.get(slug)
            weapons[slug]['feed'] = feeding(slug, family, profile, pistols[final_slug] if final_slug else None)
            if final_slug:
                fitted = fitted_contacts(final_slug)
                weapons[slug]['lineupModel'] = final_slug
                weapons[slug]['displayName'] = lineup_models[final_slug]['name']
                for key in ('returnSocket','interceptDisk','cylinderFace','cylinderPivot','cylinderOpenSide'):
                    weapons[slug]['contacts'][key] = fitted[key]
            elif family == 'pistol':
                face = profile.get('cylinderFace', [0.0, 0.088, 0.002])
                weapons[slug]['contacts']['cylinderFace'] = [round(float(v), 4) for v in face]
        if slug in mounts and slug not in POLEARMS:
            pitch,hold=mounts[slug]
            right=melee_mount(pitch,hold)
            left=melee_mount(pitch,hold,True)
            if right:
                weapons[slug]['gripRotation']=right
            if left!=right:
                weapons[slug]['leftGripRotation']=left
    assert set(weapons)==set(design)
    assert set(MELEE)=={k for k,w in weapons.items() if w['role']=='melee'}
    for config in projectiles.values():
        for effect in [config['effect'],*([config['hitEffect']] if 'hitEffect' in config else [])]:
            assert effect['preset'] in effect_packs[effect['pack']]
    return {'version':1,'fps':FPS,'space':'glTF grip-local metres, +Y up',
            'effects':{'player':'effects/player.json','combat':'effects/combat.json'},
            'actionSets':{
                'melee':{'guardToleranceDeg':42,'guardContactRadiusM':.145,
                         'counterMarkToleranceDeg':49,'resetQuietSeconds':.10,'resetSpeedMps':.18,
                         'strokeSampleWindowSeconds':.28,'markDirections':MARK_DIRECTIONS,'markEffects':mark_effects,
                         'guardBreakHoldFrame':hold_frame,'secondsPerCounterMark':.85,
                         'strokeThresholds':{s:{'minTravelM':v[0],'minSpeedMps':v[1]} for s,v in STROKES.items()}},
                'ranged':{'incomingFaceMaxAngleDeg':65,'maxCharges':1,
                          'captureResponse':'source_enemy_stagger','carryUntil':'source_riposte_window_ends'}},
            'projectiles':projectiles,'weapons':weapons}


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check',action='store_true')
    args=parser.parse_args()
    data=build()
    path=ROOT/'combat/player-weapons.json'
    text=json.dumps(data,indent=2,ensure_ascii=False,allow_nan=False)+'\n'
    if args.check:
        if not path.exists() or path.read_text()!=text:
            raise SystemExit('Player handoff differs from final GLBs. Run tools/build_player_attacks.py')
    else:
        path.write_text(text)
    print(f"{len(data['weapons'])} player weapons; {sum(len(w['actions']) for w in data['weapons'].values())} actions")

if __name__=='__main__':
    main()
