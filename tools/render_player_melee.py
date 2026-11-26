"""Play a sabre block and tracked counter through the Bailiff's exposed seal."""
from math import atan2, radians
from pathlib import Path
from tempfile import TemporaryDirectory
import json
import subprocess
import sys

import bpy
from mathutils import Euler, Vector

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
from build_attacks import Skin
from preview_rig import ClipPlayer
from render_review import camera, lamp, place, render, setup
from render_volley import Flipbooks


def world(xyz):
    x,y,z = xyz
    return Vector((x,-z,y))


def rotation(x,y,z):
    return Euler(tuple(map(radians,(x,y,z)))).to_quaternion()


def hand_pose(keys, tick):
    for a,b in zip(keys,keys[1:]):
        if tick <= b[0]:
            t=max(0,(tick-a[0])/(b[0]-a[0]))
            t=t*t*(3-2*t)
            return a[1].lerp(b[1],t), a[2].slerp(b[2],t)
    return keys[-1][1:]


def main():
    actor=json.loads((ROOT/'combat/attacks.json').read_text())['actors']['latch_bailiff']
    pack=json.loads((ROOT/'combat/player-weapons.json').read_text())
    weapon=pack['weapons']['sainted_sabre']
    scene=setup()
    scene.cycles.samples=7
    scene.render.fps=30
    for y in (-2,0,2,4):
        place('gallery_bay',(0,y,0))
    enemy=ClipPlayer(place('enemies/latch_bailiff',(0,0,0)))
    mount=place('weapons/sainted_sabre',(0,0,0))
    held=ClipPlayer(mount)
    mount.rotation_mode='QUATERNION'
    cam=camera(scene,(.08,-1.55,1.58),(.08,.05,1.54))
    cam.lens=21
    cam.clip_start=.03
    lamp((-.63,-.55,2.25),(0,.08,1.4),75,(1,.76,.54),.7)
    lamp((.65,.75,1.94),(0,0,1.4),90,(.51,.67,1),.6)
    lamp((-.35,-1.44,1.8),(.25,-.7,1.38),16,(.74,.86,1),.45)
    fx={k:Flipbooks(scene,json.loads((ROOT/'effects'/f'{k}.json').read_text()))
        for k in ('player','combat')}
    skin=Skin(ROOT/actor['asset'])
    attack=actor['attack']
    block=attack['activeFrames'][0]
    counter=block+12
    attack_clip=attack['clip']
    def socket(clip,tick,key):
        return world(skin.pose_point(clip,tick,actor['sockets'][key]))
    clash=socket(attack_clip,block,'weapon')
    rules=pack['actionSets']['melee']
    hold=rules['guardBreakHoldFrame']
    target=socket('stagger',hold,'weakpoint')
    contacts=weapon['contacts']
    near,far=map(world,contacts['guardSegment'])
    guard_axis=world(attack['guardAxis'])
    guard_q=(far-near).normalized().rotation_difference(guard_axis)
    guard_pos=clash-guard_q@((near+far)*.5)
    tip=world(contacts['strikeFace']['center'])
    strike_q=rotation(-41,2,-5)
    strike_pos=target-strike_q@tip
    ready=(Vector((.24,-1.03,1.17)),rotation(-8,-8,-12))
    keys=[(0,*ready),(6,*ready),(block-4,guard_pos,guard_q),(block,guard_pos,guard_q),
          (block+3,guard_pos+Vector((.01,-.035,-.025)),guard_q)]
    strokes=[]
    for i,mark in enumerate(weapon['actions']['counter']['marks']):
        x,up,forward=rules['markDirections'][mark]
        direction=Vector((x,forward,up)).normalized()
        start=counter+24*i
        hit=start+8
        # Each fresh stroke begins after a four-frame quiet interval, then
        # passes through the seal along the requested signed direction.
        before=strike_pos-direction*.18
        after=strike_pos+direction*.12
        keys.extend([(start-4,before,strike_q),(start,before,strike_q),
                     (hit,strike_pos,strike_q),(hit+4,after,strike_q)])
        strokes.append((start,hit,direction,mark))
    finish=strokes[-1][1]
    keys.append((finish+20,*ready))
    # A successful block and the end of the example counter physically meet their targets.
    assert (guard_pos+guard_q@((near+far)*.5)-clash).length<.001
    assert (strike_pos+strike_q@tip-target).length<.001
    def draw(pack_id,preset,point,age,axis=None):
        art=fx[pack_id]
        if 0<=age<art.config['presets'][preset]['lifeS']:
            obj=art.draw(preset,point,age)
            if axis is not None:
                v=scene.camera.rotation_euler.to_matrix().transposed()@axis
                obj.rotation_euler.rotate_axis('Z',atan2(v.y,v.x))
    with TemporaryDirectory() as tmp:
        dest=Path(tmp)
        for index,tick in enumerate(range(0,keys[-1][0]+1,2)):
            for art in fx.values():
                art.clear()
            recoil=min(hold,tick-block)+max(0,tick-finish)
            enemy.sample(attack_clip if tick<=block else 'stagger',tick if tick<=block else min(36,recoil))
            if tick<block:
                held.sample('strike',0)
            elif tick<counter:
                held.sample('guard_impact',tick-block)
            else:
                held.sample('counter',min(21,tick-max(start for start,_,_,_ in strokes if start<=tick)))
            mount.location,mount.rotation_quaternion=hand_pose(keys,tick)
            pos=mount.location+mount.rotation_quaternion@tip
            if tick<=attack['tellFrames'][1]:
                draw('combat','tell_guard',socket(attack_clip,tick,'weapon'),tick/30,guard_axis)
            draw('player','player_parry',clash,(tick-block)/30)
            reveal=block+8
            for start,hit,direction,mark in strokes:
                if reveal<=tick<hit:
                    draw('player',rules['markEffects'][mark]['preset'],target+Vector((0,-.035,0)),
                         (tick-reveal)/30,direction)
                if start+4<=tick<=hit:
                    draw('player','player_edge',pos,(tick-start-4)/30,direction)
                draw('player','player_counter',target,(tick-hit)/30)
                reveal=hit
            render(scene,dest/f'{index:03}.png',512,352)
        subprocess.run(['ffmpeg','-v','error','-y','-framerate','15','-i',str(dest/'%03d.png'),
                        '-c:v','libwebp_anim','-quality','85','-loop','0',
                        str(ROOT/'review/player-melee.webp')],check=True)

if __name__=='__main__':
    main()
