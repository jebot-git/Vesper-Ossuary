"""Render an animated review of the shipping skeletal clips, with a fixed camera per actor."""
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

# Show handheld, quadruped and fixed-mount actions without moving the review camera.
ACTORS = ('latch_bailiff', 'bridle_hound', 'widows_oculus')
HERTZ = 10


def sample_actor(slug, catalog, dest):
    scene = setup()
    scene.render.film_transparent = True
    scene.render.fps = 30
    scene.cycles.samples = 6
    place(Path(catalog[slug]['file']).relative_to('assets').with_suffix('').as_posix(), (0, 0, 0))
    rig = next(obj for obj in scene.objects if obj.type == 'ARMATURE')
    mesh = next(obj for obj in scene.objects if obj.type == 'MESH')
    actions = {a.name: a for a in bpy.data.actions}
    attack = next(name for name in actions if name.startswith('attack_'))
    move = 'dodge' if 'dodge' in actions else 'fold'
    names = [attack, move, 'stagger', 'counter']

    def sample(name, tick):
        action = actions[name]
        rig.animation_data.action = action
        rig.animation_data.action_slot = action.slots[0]
        t = action.frame_range[0] + tick
        scene.frame_set(floor(t), subframe=t % 1)

    low = Vector((100, 100, 100))
    high = -low
    for name in names:
        start, end = actions[name].frame_range
        for tick in range(0, round(end-start)+1, 3):
            sample(name, tick)
            posed = mesh.evaluated_get(bpy.context.evaluated_depsgraph_get())
            for corner in posed.bound_box:
                point = posed.matrix_world @ Vector(corner)
                for axis in range(3):
                    low[axis] = min(low[axis], point[axis])
                    high[axis] = max(high[axis], point[axis])
    center = (low + high) / 2
    span = max(high-low)
    direction = Vector((.93, -2, .39))
    cam = camera(scene, center+direction*span, center)
    cam.type = 'ORTHO'
    cam.clip_start = .001
    rot = scene.camera.rotation_euler.to_matrix().transposed()
    projected = [rot @ (Vector((x,y,z))-center) for x in (low.x,high.x)
                 for y in (low.y,high.y) for z in (low.z,high.z)]
    cam.ortho_scale = 1.05 * max(max(p[k] for p in projected)-min(p[k] for p in projected) for k in (0,1))
    for delta, power, color in [((-.9,-1.25,1.7),84,(1,.8,.62)),((1.4,-.65,.8),53,(.67,.82,1)),((0,1.2,1.1),90,(1,.67,.4))]:
        lamp(center+Vector(delta)*span, center, power*span**2, color, span)
    frames = []
    for name in names:
        start, end = actions[name].frame_range
        for tick in range(0, round(end-start), 30//HERTZ):
            sample(name, tick)
            filename = dest/f'{slug}-{name}-{tick}.png'
            render(scene, filename, 256, 256)
            frames.append({'clip':name, 'tick':tick, 'file':filename.name})
    return frames


if __name__ == '__main__':
    catalog = json.loads((ROOT/'review/catalog.json').read_text())
    with TemporaryDirectory() as tmp:
        dest = Path(tmp)
        sequence = {catalog[slug]['name']:sample_actor(slug,catalog,dest) for slug in ACTORS}
        (dest/'sequence.json').write_text(json.dumps(sequence))
        subprocess.run(['python3',str(ROOT/'tools/combat_sheet.py'),str(dest)],check=True)
