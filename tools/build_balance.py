"""Resolve authored balance into the same asset IDs and clip keys used by combat playback."""
import argparse
import json
import math
from pathlib import Path
import sys

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))
from library.armour_sets import SETS
from library.balance import ARMOUR, ARMOURED, ATTUNED, ENCOUNTER_BANDS, FRAGILE, SET_TRIM, SLOTS, WEIGHT_KG


def weapon_stats(slug, record, seconds_per_mark):
    kg=WEIGHT_KG[slug]
    style=record['technique'].get('stroke', record['family'])
    precision=style in ('knuckle','point','hook','pistol','rifle','crossbow') or slug in ('cistern_talon','twilight_shear','monastic_fan')
    skill='ninja' if precision else 'fighter'
    base=round(8+2.9*kg)
    damage='physical'
    if record['family']=='relic':
        skill='wizard' if slug=='mortuary_orrery' else 'priest'
        damage='magic'
        base+=5
    elif slug in ('trinity_flame','comet_brood','vesper_bellows'):
        damage='fire'
    elif slug in ('embalmer_comb','fever_spur','widow_braid','rose_of_thorns','hypnotists_plumb','ossicle_hive'):
        damage='poison'
    elif slug in ('star_almanac','borrowed_minute','sigil_fingers'):
        damage='magic'
    costs=max(1,math.ceil(kg))
    actions={}
    for key,action in record['actions'].items():
        # Intercept and guard are confirmed defence events. Rearm is a visual
        # state; it spends no additional resources and grants no practice.
        power={'strike':base,'counter':round(base*1.45),'fire':base,'riposte':base+8}.get(key,0)
        if key=='fire' and record['feed']['capacity']==1:
            power=max(22,round(power*1.6))
        if key=='fire' and slug in {'condemned_visage','pilgrims_compass','baroness_glass','sigil_fingers','borrowed_minute','vesper_bellows'}:
            power={'condemned_visage':19,'pilgrims_compass':11,'baroness_glass':12,
                   'sigil_fingers':15,'borrowed_minute':11,'vesper_bellows':10}[slug]
        xp={'strike':10,'counter':20,'guard':9,'fire':10,'intercept':13,'riposte':24,'rearm':0,'breach':0}[key]
        stamina=0 if key in ('rearm','breach') else (1 if key in ('guard','intercept','riposte') else costs)
        if key=='intercept' or key=='riposte':
            branch,specialty='priest','defend'
        elif key=='guard':
            branch,specialty='fighter','parry'
        elif skill=='ninja':
            branch,specialty=skill,'shoot' if record['role']=='ranged' else 'fight'
        elif skill=='fighter':
            branch,specialty=skill,('thrust' if style in ('point','long_point') else
                                    'club' if style in ('hammer','shield','pendulum') else 'swing')
        else:
            branch,specialty=skill,'air' if skill=='wizard' else 'influence'
        actions[key]={
            'clip':action['clip'],'discipline':branch,'skill':specialty,'damageType':'magic' if key=='riposte' else damage,
            'power':power,'guardPressure':base//2+(5 if style in ('shield','hammer','long_edge') else 2) if key=='strike' else 0,
            'stamina':stamina,'mana':2 if key=='fire' and record['family']=='relic' else 0,'practice':xp,
        }
    stats={'weightKg':kg,'family':record['family'],'actions':actions}
    if record['role']=='melee':
        stats['counterMarks']=len(record['actions']['counter']['marks'])
        stats['secondsPerMark']=seconds_per_mark
    return stats


def enemy_stats(slug, record, band):
    move=record['attack']['clip'].removeprefix('attack_')
    heavy=slug in ARMOURED
    fragile=slug in FRAGILE
    hp=16+band*11+(14 if heavy else 0)-(9 if fragile else 0)
    affinity=next((element for element,cast in ATTUNED.items() if slug in cast.split()),None)
    if not affinity and move=='volley':
        affinity='magic'
    resist={k:0 for k in ('physical','fire','poison','magic')}
    if affinity:
        resist[affinity]=28
        resist[{'fire':'magic','magic':'physical','poison':'fire'}[affinity]]=-12
    if slug in ('pallbearer_sow','siphon_courser','hearth_chimera','ambulance_star','flue_keeper'):
        resist['poison']=-20
    if heavy:
        resist['physical']+=22
    if fragile:
        resist['physical']-=12
    impact=4+band*3+{'sweep':1,'crush':5,'tackle':3,'thrust':2,'volley':0}[move]
    if slug=='bridle_hound':
        impact=6
    actions={}
    for key in ('attack','counter','movement','stagger'):
        action=record[key]
        power=impact if key=='attack' else round(impact*.78) if key=='counter' else 0
        element=affinity or 'physical'
        if key=='counter':
            # These wounded creatures expose a second delivery mechanism.
            if slug in ('cradle_widow','ink_surgeon','rosary_asp'):
                element='physical'  # sweeping legs and surgical blades
            elif slug in ('siphon_courser','hearse_crab','undertow_usher'):
                element='poison'    # leaking siphon, spoiled carrion and bilge
            elif slug in ('tithe_weight','wax_arbitrator'):
                element='fire'      # furnace ballast and molten wax
        actions[key]={'clip':action['clip'],'damageType':element,'power':power}
        if power:
            actions[key]['response']=action['response']
    return {'band':band,'health':hp,'guard':10+4*band+(8 if heavy else 0),
            'resistPercent':resist,'riposteWindowSeconds':record['stagger']['riposteHoldSeconds'],'actions':actions}


def generate():
    def read(name):
        return json.loads((ROOT/name).read_text())
    player=read('combat/player-weapons.json')
    weapons=player['weapons']
    enemies=read('combat/attacks.json')['actors']
    catalogue=read('armour/catalog.json')['sets']
    bands={s:b for b,names in enumerate(ENCOUNTER_BANDS,1) for s in names.split()}
    assert bands.keys()==enemies.keys() and WEIGHT_KG.keys()==weapons.keys()
    assert set(catalogue)==set(SET_TRIM)==set(SETS)
    armour={}
    for slug,design in SETS.items():
        mass,protection=ARMOUR[design.weight_class]
        extra,factor,magic,fire,poison=SET_TRIM[slug]
        pieces={}
        for i,slot in enumerate(SLOTS):
            asset=catalogue[slug]['pieces'][slot]['asset']
            assert (ROOT/asset).is_file(),asset
            pieces[slot]={'asset':asset,'weightKg':round(mass[i]*factor,2),
                          'defence':{'physical':protection[i]+extra,'magic':magic,'fire':fire,'poison':poison}}
        armour[slug]={'weightClass':design.weight_class,'pieces':pieces}
    return {'version':1,'armour':armour,'weapons':{k:weapon_stats(k,v,player['actionSets']['melee']['secondsPerCounterMark']) for k,v in weapons.items()},
            'enemies':{k:enemy_stats(k,v,bands[k]) for k,v in enemies.items()}}


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check',action='store_true')
    args=parser.parse_args()
    out=ROOT/'combat/balance.json'
    body=json.dumps(generate(),indent=2)+'\n'
    if args.check:
        if not out.is_file() or out.read_text()!=body:
            sys.exit('Regenerate the balance manifest')
    else:
        out.write_text(body)
    print('32 armour sets, 128 pieces, 65 weapons and 67 enemies')
