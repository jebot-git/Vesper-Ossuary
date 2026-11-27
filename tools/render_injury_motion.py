"""Compare shipping attack poses, or render the body-horror beast refinement sheet."""
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

ROOT=Path(__file__).resolve().parents[1]
if '--assemble' in sys.argv:
    beasts='--beasts' in sys.argv
    images=[arg for arg in sys.argv[2:] if arg!='--beasts']
    from PIL import Image,ImageDraw,ImageFont
    if beasts:
        from io import BytesIO
        columns=['Previous export','Refined anatomy','Held tell  /  frame 24','Ruptured release  /  frame 28']
        names=['Bridle Hound','Choir Clam']
        cell=420
    else:
        columns=['Intact · held tell','Intact · release','Ruptured · held tell','Ruptured · release']
        names=['Ink surgeon','Window moth']
        cell=300
    row=cell+30
    page=Image.new('RGB',(4*cell,2*row+46),'#211f26')
    draw=ImageDraw.Draw(page)
    font=ImageFont.load_default_imagefont()
    for i,header in enumerate(columns):
        draw.text((8+i*cell,8),header,font=font,fill='#e8bd87')
    for i,img in enumerate(images):
        if beasts and i%4==0:
            # Keep the reference photograph tied to the pre-refinement export.
            path=f'review/cutouts/enemies/{img}.png'
            picture=Image.open(BytesIO(subprocess.check_output(['git','show','4ef237c:'+path],cwd=ROOT)))
            picture=picture.resize((cell,cell),Image.Resampling.LANCZOS)
        else:
            picture=Image.open(img)
        with picture:
            page.paste(picture,(cell*(i%4),35+row*(i//4)),picture)
    for i,name in enumerate(names):
        draw.text((8,37+cell+i*row),name,font=font,fill='#f0e4cf')
    output='beast-refinement.jpg' if beasts else 'injury-motion.jpg'
    page.save(ROOT/'review'/output,quality=93)
    sys.exit(0)

import bpy
from mathutils import Vector
sys.path.insert(0,str(ROOT/'tools'))
from render_review import setup,place,camera,lamp,render

with TemporaryDirectory() as tmp:
    src=Path(tmp)
    images=[]
    beasts='--beasts' in sys.argv
    actors=[('bridle_hound','attack_tackle'),('choir_clam','attack_volley')] if beasts else [('ink_surgeon','attack_sweep'),('window_moth','attack_volley')]
    for slug,attack in actors:
        scene=setup()
        scene.render.film_transparent=True
        scene.render.fps=30
        scene.cycles.samples=12 if beasts else 4
        place('enemies/'+slug,(0,0,0))
        rig=next(o for o in scene.objects if o.type=='ARMATURE')
        mesh=next(o for o in rig.children if o.type=='MESH')
        def take(name,tick):
            action=bpy.data.actions[name]
            rig.animation_data.action=action
            rig.animation_data.action_slot=action.slots[0]
            scene.frame_set(int(action.frame_range[0])+tick)
        cols=[(attack,24),(attack,28),('rupture_attack',24),('rupture_attack',28)]
        if beasts:
            images.append(slug)
            cols=[('idle',0),(attack,24),('rupture_attack',28)]
        corners=[]
        for name,tick in cols:
            take(name,tick)
            actor=mesh.evaluated_get(bpy.context.evaluated_depsgraph_get())
            corners.extend(actor.matrix_world @ Vector(c) for c in actor.bound_box)
        center=Vector([(max(p[k] for p in corners)+min(p[k] for p in corners))/2 for k in range(3)])
        span=max(max(p[k] for p in corners)-min(p[k] for p in corners) for k in range(3))
        angle=(1.65,-2.2,.78) if beasts and slug=='bridle_hound' else (1.1,-2.6,.62)
        cam=camera(scene,center+Vector(angle)*span,center)
        cam.type='ORTHO'
        projection=scene.camera.rotation_euler.to_matrix().transposed()
        view=[projection @ (p-center) for p in corners]
        cam.ortho_scale=1.02*max(max(p[k] for p in view)-min(p[k] for p in view) for k in (0,1))
        for axis,power,color in [((-.9,-1,1.5),125,(1,.82,.72)),((1.4,-.8,.8),73,(.63,.81,1)),((0,1.3,1),105,(1,.57,.40))]:
            lamp(center+Vector(axis)*span,center,power*span**2,color,span)
        for name,tick in cols:
            take(name,tick)
            img=src/f'{slug}-{name}-{tick}.png'
            resolution=420 if beasts else 300
            render(scene,img,resolution,resolution)
            images.append(str(img))
    subprocess.run(['python3',__file__,'--assemble',*(['--beasts'] if beasts else []),*images],check=True)
