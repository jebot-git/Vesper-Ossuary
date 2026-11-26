"""Render the selected exports at rest and at the peak of their authored tell."""
from math import floor
from pathlib import Path
from tempfile import TemporaryDirectory
import sys
import subprocess
import bpy
from mathutils import Vector

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
from render_review import setup,place,lamp,camera,render

ENEMIES=['latch_bailiff','mirrorgraft','pallbearer_sow','lamp_medusa','widows_oculus']
WEAPONS=['court_seal','rose_window']

def frame(label,dst):
    path=('enemies/' if label in ENEMIES else 'weapons/')+label
    scene=setup()
    scene.render.film_transparent=True
    place(path,(0,0,0))
    rig=next(o for o in scene.objects if o.type=='ARMATURE') if label in ENEMIES else None
    if rig:
        action=bpy.data.actions['omen']
        rig.animation_data.action=action
        rig.animation_data.action_slot=action.slots[0]

    def pose(phase):
        if rig:
            lo,hi=action.frame_range
            at=lo+(hi-lo)*phase
            scene.frame_set(floor(at),subframe=at%1)
        bpy.context.view_layer.update()
    def vertices():
        deps=bpy.context.evaluated_depsgraph_get()
        for obj in scene.objects:
            if obj.type=='MESH' and obj.visible_get():
                evaluated=obj.evaluated_get(deps)
                yield from (evaluated.matrix_world@v.co for v in evaluated.data.vertices)
    sequence=[0,.625] if rig else [0]
    pts=[]
    for phase in sequence:
        pose(phase)
        pts.extend(vertices())
    low=Vector([min(v[k] for v in pts) for k in range(3)])
    high=Vector([max(v[k] for v in pts) for k in range(3)])
    mid=(low+high)/2
    span=max(high-low)
    direction=Vector((.48,-2,.23)) if rig else Vector((1.15,-2,.75))
    cam=camera(scene,mid+direction*span,mid)
    cam.type='ORTHO'
    cam.clip_start=.001
    rot=scene.camera.rotation_euler.to_matrix().transposed()
    proj=[rot@(p-mid) for p in pts]
    cam.ortho_scale=max(max(p[k] for p in proj)-min(p[k] for p in proj) for k in (0,1))*1.15
    for d,power,col in [((-.9,-1.25,1.7),84,(1,.8,.62)),((1.4,-.65,.8),53,(.67,.82,1)),((0,1.2,1.1),90,(1,.67,.4))]:
        lamp(mid+Vector(d)*span,mid,power*span**2,col,span)
    for i,phase in enumerate(sequence):
        pose(phase)
        render(scene,dst/f'{label}-{i}.png',360,360)
    if not rig:
        sight=Vector((0,.08,.29 if label=='rose_window' else .22))
        scene.camera.location=sight+Vector((-.012,-.87,.018))
        cam.type='PERSP'
        cam.lens=32
        from render_review import aim
        aim(scene.camera,sight)
        render(scene,dst/f'{label}-1.png',360,360)

if __name__=='__main__':
    with TemporaryDirectory() as tmp:
        dst=Path(tmp)
        for label in ENEMIES+WEAPONS:
            frame(label,dst)
        # Use system Pillow for the labeled sheet, independent of Blender's Python.
        subprocess.run(['python3',str(ROOT/'tools/refinement_sheet.py'),str(dst)],check=True)
