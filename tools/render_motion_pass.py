"""Render synchronized attack clips from the three published enemy GLBs.

blender -b --factory-startup --python-exit-code 1 -P tools/render_motion_pass.py
The output is review/motion-pass.webp; no source or catalog files are changed.
"""
from math import floor
from pathlib import Path
import json
import subprocess
import sys
from tempfile import TemporaryDirectory

import bpy
from mathutils import Vector

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
from render_review import setup, place, camera, lamp, render

ACTORS = ('bridle_hound', 'window_moth', 'ink_surgeon')
# All three primary attacks have 48 intervals at 30 Hz. Sample every two
# frames and include frame 48 so the completed recovery is visible.
TICKS = tuple(range(0, 49, 2))


def capture(slug, catalog, directory):
    scene = setup()
    scene.render.film_transparent = True
    scene.render.fps = 30
    scene.cycles.samples = 6
    asset = Path(catalog[slug]['file']).relative_to('assets').with_suffix('').as_posix()
    place(asset, (0, 0, 0))
    rig = next(obj for obj in scene.objects if obj.type == 'ARMATURE')
    mesh = next(obj for obj in rig.children if obj.type == 'MESH')
    actions = {a.name: a for a in bpy.data.actions}
    attack = next(name for name in actions if name.startswith('attack_'))
    action = actions[attack]
    start, end = action.frame_range
    if round(end - start) != 48:
        raise ValueError(f'{slug}: expected a 48-frame attack, got {end-start}')
    rig.animation_data.action = action
    rig.animation_data.action_slot = action.slots[0]

    def sample(tick):
        t = start + tick
        scene.frame_set(floor(t), subframe=t % 1)

    low, high = Vector((100, 100, 100)), Vector((-100, -100, -100))
    for tick in TICKS:
        sample(tick)
        posed = mesh.evaluated_get(bpy.context.evaluated_depsgraph_get())
        for corner in posed.bound_box:
            point = posed.matrix_world @ Vector(corner)
            for axis in range(3):
                low[axis] = min(low[axis], point[axis])
                high[axis] = max(high[axis], point[axis])
    center = (low + high) / 2
    span = max(high - low)
    cam = camera(scene, center + Vector((.93, -2, .39)) * span, center)
    cam.type = 'ORTHO'
    cam.clip_start = .001
    rot = scene.camera.rotation_euler.to_matrix().transposed()
    projected = [rot @ (Vector((x, y, z)) - center) for x in (low.x, high.x)
                 for y in (low.y, high.y) for z in (low.z, high.z)]
    cam.ortho_scale = 1.08 * max(max(p[k] for p in projected) - min(p[k] for p in projected) for k in (0, 1))
    for delta, power, color in [((-.9,-1.25,1.7),84,(1,.8,.62)), ((1.4,-.65,.8),53,(.67,.82,1)), ((0,1.2,1.1),90,(1,.67,.4))]:
        lamp(center + Vector(delta)*span, center, power*span**2, color, span)
    for tick in TICKS:
        sample(tick)
        render(scene, directory / f'{slug}-{tick:03}.png', 320, 320)
    return attack


if __name__ == '__main__':
    catalog = json.loads((ROOT / 'review/catalog.json').read_text())
    with TemporaryDirectory() as tmp:
        directory = Path(tmp)
        clips = {slug: capture(slug, catalog, directory) for slug in ACTORS}
        # Assemble with the project's bitmap-font review pipeline outside Blender.
        assemble = r'''import json, sys
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
root, folder, clips = Path(sys.argv[1]), Path(sys.argv[2]), json.loads(sys.argv[3])
font = ImageFont.load_default_imagefont()
actors = ('bridle_hound','window_moth','ink_surgeon')
for n,tick in enumerate(range(0,49,2)):
    page=Image.new('RGB',(960,385),'#211f26'); draw=ImageDraw.Draw(page)
    phase='TELL' if tick <= 24 else 'RELEASE' if tick < 28 else 'CONTACT' if tick <= 32 else 'RECOVERY'
    for i,slug in enumerate(actors):
        x=i*320
        with Image.open(folder/f'{slug}-{tick:03}.png') as sprite: page.paste(sprite,(x,30),sprite)
        draw.text((x+10,8),slug.replace('_',' ').title()+' / '+clips[slug],font=font,fill='#f0e4cf')
        draw.text((x+10,355),f'{phase}  |  frame {tick:02}/48  |  {tick/30:.2f} s',font=font,fill='#e1b781')
    page.save(folder/f'frame-{n:03}.png')
'''
        subprocess.run(['python3', '-c', assemble, str(ROOT), str(directory), json.dumps(clips)], check=True)
        subprocess.run(['ffmpeg','-v','error','-y','-framerate','15','-i',str(directory/'frame-%03d.png'),
                        '-c:v','libwebp_anim','-quality','86','-loop','0',str(ROOT/'review/motion-pass.webp')],check=True)
