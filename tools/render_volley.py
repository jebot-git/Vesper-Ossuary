"""Play a shipped volley, its sprite flipbooks and its sockets in a two-metre lane."""
from pathlib import Path
import json
import subprocess
import sys
from tempfile import TemporaryDirectory

import bpy
from mathutils import Matrix, Quaternion, Vector

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
from preview_rig import ClipPlayer
from render_review import camera, lamp, place, render, setup


class Flipbooks:
    def __init__(self, scene, config):
        self.scene = scene
        self.config = config
        self.objects = []
        mat = bpy.data.materials.new('Combat sprites')
        mat.use_nodes = True
        nodes = mat.node_tree.nodes
        nodes.clear()
        link = mat.node_tree.links.new
        color = nodes.new('ShaderNodeTexImage')
        color.image = bpy.data.images.load(str(ROOT/'effects'/config['atlas']))
        mask = nodes.new('ShaderNodeTexImage')
        mask.image = bpy.data.images.load(str(ROOT/'effects'/config['emissionAtlas']))
        mask.image.colorspace_settings.name = 'Non-Color'
        # The dark outline is unlit. Only the selected bright pixels receive extra gain.
        gain = nodes.new('ShaderNodeMath')
        gain.operation = 'MULTIPLY_ADD'
        instance = nodes.new('ShaderNodeObjectInfo')
        link(instance.outputs['Color'],gain.inputs[1])
        gain.inputs[2].default_value = .82
        link(mask.outputs['Color'],gain.inputs[0])
        glow = nodes.new('ShaderNodeEmission')
        link(color.outputs['Color'],glow.inputs['Color'])
        link(gain.outputs[0],glow.inputs['Strength'])
        alpha = nodes.new('ShaderNodeMixShader')
        link(color.outputs['Alpha'],alpha.inputs[0])
        link(nodes.new('ShaderNodeBsdfTransparent').outputs[0],alpha.inputs[1])
        link(glow.outputs[0],alpha.inputs[2])
        link(alpha.outputs[0],nodes.new('ShaderNodeOutputMaterial').inputs['Surface'])
        self.material = mat

    def clear(self):
        for obj in self.objects:
            mesh = obj.data
            bpy.data.objects.remove(obj,do_unlink=True)
            bpy.data.meshes.remove(mesh)
        self.objects.clear()

    def draw(self, preset, point, age):
        recipe = self.config['presets'][preset]
        card = self.config['sprites'][recipe['sprite']]
        frames = card['framesPx']
        index = int(age*card['fps'])
        index = index%len(frames) if card['playback']=='loop' else min(index,len(frames)-1)
        x,y,w,h = frames[index]
        width,height = self.config['atlasSizePx']
        u0,u1,v0,v1 = x/width,(x+w)/width,1-(y+h)/height,1-y/height
        r = recipe['diameterM']/2
        mesh = bpy.data.meshes.new(preset)
        mesh.from_pydata([(-r,-r,0),(r,-r,0),(r,r,0),(-r,r,0)],[],[(0,1,2,3)])
        layer = mesh.uv_layers.new(name='Flipbook')
        for loop,uv in zip(layer.data,[(u0,v0),(u1,v0),(u1,v1),(u0,v1)]):
            loop.uv = uv
        mesh.materials.append(self.material)
        obj = bpy.data.objects.new(preset,mesh)
        self.scene.collection.objects.link(obj)
        obj.color = (recipe['emissionGain'],)*3+(1,)
        obj.location = point
        obj.rotation_euler = self.scene.camera.rotation_euler
        obj.visible_shadow = False
        self.objects.append(obj)
        return obj


def main():
    data = json.loads((ROOT/'combat/attacks.json').read_text())
    fx = json.loads((ROOT/'effects/combat.json').read_text())
    player = json.loads((ROOT/'combat/player-weapons.json').read_text())
    actions = player['weapons']['rose_window']['actions']
    actor = data['actors']['widows_oculus']
    attack = actor['attack']
    scene = setup()
    scene.cycles.samples = 8
    scene.render.fps = 30
    for y in (-2,0,2):
        place('gallery_bay',(0,y,0))
    wall = place('dungeon/ward_partition',(0,.66,0))
    wall.scale.z = 1.22
    weapon = place('weapons/rose_window',(.18,-1.686,.99))
    held = ClipPlayer(weapon)
    enemy = ClipPlayer(place('enemies/widows_oculus',(0,.24,.86)))
    rig = enemy.rig
    eye = Vector((0,-2.1,1.55))
    cam = camera(scene,eye,(0,.12,1.42))
    cam.lens = 24
    cam.clip_start = .04
    lamp((-.72,-.62,2.2),(0,.2,1.4),90,(1,.72,.45),.8)
    lamp((.6,-.8,1.45),(0,.25,1.55),40,(.53,.73,1),.5)
    lamp((.25,-2.0,1.8),(.2,-1.65,1.28),7,(1,.84,.61),.3)
    cards = Flipbooks(scene,fx)
    player_fx = json.loads((ROOT/'effects/player.json').read_text())
    player_cards = Flipbooks(scene,player_fx)
    def socket(key):
        entry = actor['sockets'][key]
        bone = rig.pose.bones[entry['joint']]
        # The offset is in original glTF joint coordinates. Blender can reorient
        # imported bones. Transfer the bind-space vector through its pose delta.
        rest = nodes[entry['joint']]
        x,y,z = rest @ Vector(entry['offsetM'])
        bind = Vector((x,-z,y))
        current = rig.matrix_world @ bone.matrix @ bone.bone.matrix_local.inverted()
        return current @ bind

    # glTF inverse bind matrices map actor coordinates to joint coordinates.
    import struct
    blob = (ROOT/'assets/enemies/widows_oculus.glb').read_bytes()
    n = struct.unpack_from('<I',blob,12)[0]
    gltf = json.loads(blob[20:20+n])
    skin = gltf['skins'][0]
    acc = gltf['accessors'][skin['inverseBindMatrices']]
    view = gltf['bufferViews'][acc['bufferView']]
    nodes = {}
    for i,node in enumerate(skin['joints']):
        start = 28+n+view.get('byteOffset',0)+acc.get('byteOffset',0)+i*64
        values = struct.unpack_from('<16f',blob,start)
        inverse = Matrix([values[j:j+4] for j in range(0,16,4)]).transposed()
        nodes[gltf['nodes'][node]['name']] = inverse.inverted()
    pattern = data['patterns'][attack['pattern']]
    release = attack['activeFrames'][0]
    shots = []
    guard = Vector((.18,-1.65,1.22))
    for shot in pattern['shots']:
        launch = release+shot['delayFrames']
        enemy.sample(attack['clip'],min(launch,48))
        origin = socket(shot['source'])
        dx,dy = shot['targetOffsetM']
        shots.append((launch,origin,guard+Vector((dx,0,dy)),shot['projectile'],shot['flightSeconds']))
    catch = next(shot for shot in shots if shot[3]=='catch')
    caught = round(catch[0] + catch[-1]*30)
    trigger_tick = caught+8
    return_tick = trigger_tick + actions['riposte']['releaseFrame']
    enemy.sample('stagger',actor['stagger']['holdFrameOnIntercept'])
    target = socket('weakpoint')
    # Read the held weapon's actual grip-local return socket and aim axis.
    raw = (ROOT/'assets/weapons/rose_window.glb').read_bytes()
    size = struct.unpack_from('<I',raw,12)[0]
    release_socket = json.loads(raw[20:20+size])['meshes'][0]['extras']['vesperCombat']['returnSocket']
    def blender_point(xyz):
        x,y,z = xyz
        return Vector((x,-z,y))
    local_socket = blender_point(release_socket['center'])
    forward = blender_point(release_socket['direction'])
    aim = forward.rotation_difference((target-weapon.location-local_socket).normalized())
    # A second iteration accounts for the offset aperture turning with the hand.
    aim = forward.rotation_difference((target-weapon.location-(aim @ local_socket)).normalized())
    launch_point = weapon.location + aim @ local_socket
    flight_ticks = 30*(target-launch_point).length/data['projectiles']['return']['speedMps']
    hit = return_tick + flight_ticks
    weapon.rotation_mode = 'QUATERNION'
    with TemporaryDirectory() as tmp:
        dest = Path(tmp)
        final = round(hit)+18
        for index,tick in enumerate(range(0,final+1,2)):
            cards.clear()
            player_cards.clear()
            clip = 'stagger' if tick>=caught else attack['clip']
            hold = actor['stagger']['holdFrameOnIntercept']
            reaction = min(tick-caught,hold) + max(0,tick-hit)
            enemy.sample(clip,min(reaction,36) if tick>=caught else min(tick,48))
            if tick<trigger_tick:
                held.sample('intercept',max(0,tick-caught))
            elif tick-trigger_tick<=actions['riposte']['durationFrames']:
                held.sample('riposte',tick-trigger_tick)
            else:
                held.sample('rearm',tick-trigger_tick-actions['riposte']['durationFrames'])
            blend = max(0,min(1,(tick-caught)/(return_tick-caught)))
            weapon.rotation_quaternion = Quaternion().slerp(aim,blend)
            if tick<=attack['tellFrames'][1]:
                cards.draw('tell_volley',socket('weapon')+Vector((0,-.04,0)),tick/30)
            for event in attack['events']:
                age = (tick-event['frame'])/30
                if event['fx']=='weapon_release' and 0<=age<fx['presets']['weapon_release']['lifeS']:
                    cards.draw('weapon_release',socket(event['socket']),age)
            for launch,origin,end,projectile,flight in shots:
                age = (tick-launch)/30
                fraction = age/flight
                if 0<=fraction<=1 and (tick<caught or projectile!='catch'):
                    cards.draw(data['projectiles'][projectile]['fx'],origin.lerp(end,fraction),age)
            catch_fx = actions['intercept']['events'][0]['effect']['preset']
            if 0<=(tick-caught)/30<player_fx['presets'][catch_fx]['lifeS']:
                player_cards.draw(catch_fx,catch[2],(tick-caught)/30)
            flash_fx = actions['riposte']['events'][0]['effect']['preset']
            if 0<=(tick-return_tick)/30<player_fx['presets'][flash_fx]['lifeS']:
                player_cards.draw(flash_fx,launch_point,(tick-return_tick)/30)
            if caught+8<=tick<hit:
                cards.draw('counter_open',socket('weakpoint')+Vector((0,-.04,0)),(tick-caught-8)/30)
            if return_tick<=tick<hit:
                fraction = (tick-return_tick)/flight_ticks
                cards.draw('bolt_return',launch_point.lerp(target,fraction),(tick-return_tick)/30)
            if 0<=(tick-hit)/30<fx['presets']['weakpoint_hit']['lifeS']:
                cards.draw('weakpoint_hit',socket('weakpoint')+Vector((0,-.04,0)),(tick-hit)/30)
            render(scene,dest/f'{index:03}.png',512,352)
        subprocess.run(['ffmpeg','-v','error','-y','-framerate','15','-i',str(dest/'%03d.png'),
                        '-c:v','libwebp_anim','-quality','84','-loop','0',str(ROOT/'review/oculus-volley.webp')],check=True)

if __name__=='__main__':
    main()
