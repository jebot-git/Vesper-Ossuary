"""Render two shipping rigs at identical attack frames before and after injury."""
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

ROOT=Path(__file__).resolve().parents[1]
if '--assemble' in sys.argv:
    images=sys.argv[2:]
    from PIL import Image,ImageDraw,ImageFont
    page=Image.new('RGB',(1200,706),'#211f26')
    draw=ImageDraw.Draw(page)
    font=ImageFont.load_default_imagefont()
    for i,header in enumerate(['Intact · held tell','Intact · release','Ruptured · held tell','Ruptured · release']):
        draw.text((8+i*300,8),header,font=font,fill='#e8bd87')
    for i,img in enumerate(images):
        with Image.open(img) as picture:
            page.paste(picture,(300*(i%4),35+330*(i//4)),picture)
    for i,name in enumerate(('Ink surgeon','Window moth')):
        draw.text((8,337+i*330),name,font=font,fill='#f0e4cf')
    page.save(ROOT/'review/injury-motion.jpg',quality=93)
    sys.exit(0)

import bpy
from mathutils import Vector
sys.path.insert(0,str(ROOT/'tools'))
from render_review import setup,place,camera,lamp,render

with TemporaryDirectory() as tmp:
    src=Path(tmp)
    images=[]
    for slug,attack in [('ink_surgeon','attack_sweep'),('window_moth','attack_volley')]:
        scene=setup()
        scene.render.film_transparent=True
        scene.render.fps=30
        scene.cycles.samples=4
        place('enemies/'+slug,(0,0,0))
        rig=next(o for o in scene.objects if o.type=='ARMATURE')
        mesh=next(o for o in rig.children if o.type=='MESH')
        def take(name,tick):
            action=bpy.data.actions[name]
            rig.animation_data.action=action
            rig.animation_data.action_slot=action.slots[0]
            scene.frame_set(int(action.frame_range[0])+tick)
        cols=[(attack,24),(attack,28),('rupture_attack',24),('rupture_attack',28)]
        corners=[]
        for name,tick in cols:
            take(name,tick)
            actor=mesh.evaluated_get(bpy.context.evaluated_depsgraph_get())
            corners.extend(actor.matrix_world @ Vector(c) for c in actor.bound_box)
        center=Vector([(max(p[k] for p in corners)+min(p[k] for p in corners))/2 for k in range(3)])
        span=max(max(p[k] for p in corners)-min(p[k] for p in corners) for k in range(3))
        cam=camera(scene,center+Vector((1.1,-2.6,.62))*span,center)
        cam.type='ORTHO'
        projection=scene.camera.rotation_euler.to_matrix().transposed()
        view=[projection @ (p-center) for p in corners]
        cam.ortho_scale=1.02*max(max(p[k] for p in view)-min(p[k] for p in view) for k in (0,1))
        for axis,power,color in [((-.9,-1,1.5),125,(1,.82,.72)),((1.4,-.8,.8),73,(.63,.81,1)),((0,1.3,1),105,(1,.57,.40))]:
            lamp(center+Vector(axis)*span,center,power*span**2,color,span)
        for name,tick in cols:
            take(name,tick)
            img=src/f'{slug}-{name}-{tick}.png'
            render(scene,img,300,300)
            images.append(str(img))
    subprocess.run(['python3',__file__,'--assemble',*images],check=True)
