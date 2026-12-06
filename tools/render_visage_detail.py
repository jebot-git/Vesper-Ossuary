"""Render the exported standard pistol in side macro and through its actual sight centres.

blender -b -P tools/render_visage_detail.py [-- /path/to/baseline/assets/weapons/condemned_visage.glb]
"""
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

ROOT=Path(__file__).resolve().parents[1]


def render(sources, temp):
    import bpy
    from mathutils import Vector
    sys.path.insert(0,str(ROOT/'tools'))
    import render_review as review
    for row,source in enumerate(sources):
        for col in range(2):
            scene=review.setup()
            bpy.ops.import_scene.gltf(filepath=str(source))
            for obj in scene.objects:
                if obj.type=='ARMATURE':
                    obj.data.pose_position='REST'
            scene.world.color=(.22,.22,.24)
            scene.render.film_transparent=True
            if col==0:
                at=Vector((.034,.107,.103))
                cam=review.camera(scene,at+Vector((1,-.23,.11)),at)
                cam.type='ORTHO'
                cam.ortho_scale=.21
            else:
                at=Vector((0,.276,.171))
                cam=review.camera(scene,(0,-.36,.171),at)
                cam.lens=84
            cam.clip_start=.001
            review.lamp((.33,-.04,.40),(.02,.11,.092),7,(1,.88,.72),.2)
            review.lamp((.18,.35,.18),(.02,.11,.092),4,(.77,.86,1),.14)
            review.lamp((-.22,.22,.35),(.02,.11,.092),6,(.84,.86,1),.22)
            review.render(scene,temp/f'{row}-{col}.png',680,432)


def sheet(temp, rows):
    from PIL import Image,ImageDraw
    sys.path.insert(0,str(ROOT/'tools'))
    from render_weapon_gallery import text_large
    sheet=Image.new('RGBA',(1360,50+rows*477),'#211e24')
    text_large(sheet,(16,8),'CONDEMNED VISAGE', '#efdfcc',3)
    for row in range(rows):
        y=50+row*477
        title='ORIGINAL' if rows==2 and row==0 else 'REFITTED'
        for col,label in enumerate(('RECEIVER CAMEO','SIGHT PICTURE')):
            x=680*col
            ImageDraw.Draw(sheet).rectangle((x,y+38,x+677,y+472),fill='#4d4a4f')
            text_large(sheet,(x+18,y+4),title+'  /  '+label,'#ddc8a9',2)
            with Image.open(temp/f'{row}-{col}.png') as im:
                sheet.alpha_composite(im.convert('RGBA'),(x,y+40))
    name='condemned-visage-comparison' if rows==2 else 'condemned-visage-detail'
    sheet.convert('RGB').save(ROOT/'review'/f'{name}.jpg',quality=94,subsampling=0)


if __name__=='__main__':
    if '--sheet' in sys.argv:
        sheet(Path(sys.argv[-2]),int(sys.argv[-1]))
    else:
        sources=[ROOT/'assets/weapons/condemned_visage.glb']
        if '--' in sys.argv:
            sources.insert(0,Path(sys.argv[sys.argv.index('--')+1]).resolve())
        with TemporaryDirectory() as temp:
            render(sources,Path(temp))
            subprocess.run(['python3',__file__,'--sheet',temp,str(len(sources))],check=True)
