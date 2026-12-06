"""Compare the four fore-ends through the exported game art and grip-local sights.

blender -b --factory-startup -P tools/render_rifle_furniture.py
The default sheet includes a macro of the current inlay. To generate a
separate comparison sheet with the original side views, append
-- /path/to/old/repository with its assets/weapons and texture atlases.
"""
from pathlib import Path
import struct
import json
import subprocess
import sys
from tempfile import TemporaryDirectory

ROOT=Path(__file__).resolve().parents[1]
RIFLES={'chimes_of_ice':'Chimes of Ice','comet_brood':'Comet Brood',
        'dolmen_oracle':'Dolmen Oracle','triune_obelisk':'Triune Projector'}

def assemble(cache,compare):
    from PIL import Image,ImageDraw,ImageFont
    width,height=480,208
    sheet=Image.new('RGB',(4*width,4*(height+36)+80),'#1d1d21')
    draw=ImageDraw.Draw(sheet)
    font=ImageFont.load_default_imagefont()
    def label(x,y,caption,scale,color):
        size=int(font.getlength(caption))+2
        glyphs=Image.new('RGBA',(size,16))
        ImageDraw.Draw(glyphs).text((0,0),caption,font=font,fill=color)
        glyphs=glyphs.resize((size*scale,16*scale),Image.Resampling.NEAREST)
        sheet.paste(glyphs,(x,y),glyphs)
    label(15,8,'Rifle furniture',3,'#efe4d2')
    headers=['Archived side' if compare else 'Surface detail','Refitted side','Refitted three-quarter','Grip sightline']
    for i,name in enumerate(headers):
        label(width*i+16,52,name,2,'#cfbda7')
    for j,(slug,title) in enumerate(RIFLES.items()):
        y=80+j*(height+36)
        draw.rectangle((0,y,sheet.width,y+34),fill='#313134')
        label(15,y+8,title,2,'#efe4d2')
        for i in range(4):
            im=Image.open(cache/f'{slug}-{i}.png').convert('RGBA')
            xy=(i*width,y+34)
            draw.rectangle((*xy,xy[0]+width-2,xy[1]+height-2),fill='#424145' if i!=3 else '#555257')
            sheet.paste(im,xy,im)
    out='rifle-furniture-comparison.jpg' if compare else 'rifle-furniture-detail.jpg'
    sheet.save(ROOT/'review'/out,quality=95,subsampling=0)

def render(cache,baseline):
    sys.path.insert(0,str(ROOT/'tools'))
    import bpy
    from mathutils import Vector
    import render_review as review
    for slug in RIFLES:
        current=ROOT/'assets/weapons'/f'{slug}.glb'
        raw=current.read_bytes()
        size=struct.unpack_from('<I',raw,12)[0]
        profile=json.loads(raw[20:20+size])['meshes'][0]['extras']['vesperCombat']
        front=-profile['returnSocket']['center'][2]
        height=profile['interceptDisk']['center'][1]
        for i in range(4):
            scene=review.setup()
            scene.render.film_transparent=True
            scene.cycles.samples=24
            scene.world.color=(.27,.27,.29)
            source=baseline/'assets/weapons'/current.name if i==0 and baseline else current
            bpy.ops.import_scene.gltf(filepath=str(source))
            mid=Vector((0,(front+.15)/2,.083))
            if i==0 and not baseline:
                stations={'chimes_of_ice':.40,'comet_brood':.42,
                          'dolmen_oracle':.345,'triune_obelisk':.38}
                end=front*{'chimes_of_ice':.87,'comet_brood':.90,
                           'dolmen_oracle':.90,'triune_obelisk':.857}[slug]
                center=Vector((.024,.169+stations[slug]*(end-.169),.087))
                cam=review.camera(scene,center+Vector((1.4,-.29,.16)),center)
                cam.type='ORTHO'
                cam.ortho_scale=.18 if slug=='triune_obelisk' else .132
            elif i==3:
                position=Vector((.004,-.535,height+.009))
                target=Vector((0,front,height))
                cam=review.camera(scene,position,target)
                cam.lens=73
            else:
                direction=Vector((1,-.10,.10)) if i<2 else Vector((.85,-1.15,.64))
                cam=review.camera(scene,mid+direction.normalized()*1.7,mid)
                cam.type='ORTHO'
                cam.ortho_scale=(front-.10)*1.20 if i<2 else (front-.10)*1.03
            cam.clip_start=.001
            review.lamp((.37,.25,.72),mid,20,(1,.82,.62),.46)
            review.lamp((.42,-.35,.20),mid,8,(.65,.83,1),.28)
            review.lamp((-.23,.65,.27),mid,16,(.8,.86,1),.21)
            review.render(scene,cache/f'{slug}-{i}.png',480,208)

if __name__=='__main__':
    if '--assemble' in sys.argv:
        assemble(Path(sys.argv[-2]),sys.argv[-1]=='comparison')
    else:
        args=sys.argv[sys.argv.index('--')+1:] if '--' in sys.argv else []
        baseline=Path(args[0]).resolve() if args else None
        with TemporaryDirectory() as tmp:
            render(Path(tmp),baseline)
            subprocess.run(['python3',__file__,'--assemble',tmp,'comparison' if baseline else 'detail'],check=True)
