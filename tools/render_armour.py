"""Render the 32 assembled outfits from their runtime GLBs, grouped by load class."""
import json
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))


def render_set(slug,data,dest):
    import bpy
    from render_review import setup,camera,lamp,render
    scene=setup()
    for piece in data['pieces'].values():
        bpy.ops.import_scene.gltf(filepath=str(ROOT/piece['asset']))
    # Populate hands with the actual shared base mesh when it is staged.
    # The textile collars and hand plates are all supplied by the active arms piece.
    base=ROOT/'player/arms.glb'
    if base.is_file():
        bpy.ops.import_scene.gltf(filepath=str(base))
    scene.cycles.samples=7
    scene.render.film_transparent=True
    cam=camera(scene,(-.91,3.55,1.79),(0,.02,.98))
    cam.type='ORTHO';cam.ortho_scale=2.08
    lamp((-.8,1.8,2.8),(0,0,1.1),130,(1,.83,.68),1.8)
    lamp((1.55,1,1.7),(0,0,1.),85,(.68,.82,1),1.4)
    lamp((.1,-1.5,2.6),(0,0,1.2),185,(1,.86,.64),1.15)
    render(scene,dest/(slug+'.png'),230,340)


def sheet(sets,src,target):
    from PIL import Image,ImageDraw,ImageFont
    tile_w,tile_h=236,370
    canvas=Image.new('RGB',(tile_w*8,tile_h*4),'#242329')
    draw=ImageDraw.Draw(canvas)
    font=ImageFont.load_default_imagefont()
    for i,(slug,data) in enumerate(sets.items()):
        x=(i%8)*tile_w;y=(i//8)*tile_h
        draw.rectangle((x+2,y+2,x+tile_w-2,y+tile_h-2),fill='#343038')
        with Image.open(src/(slug+'.png')) as im:
            canvas.paste(im,(x+3,y),im)
        draw.text((x+12,y+332),data['name'],fill='#fff2d7',font=font)
        draw.text((x+12,y+349),data['weightClass'].upper()+'  /  '+data['emblem'].upper(),fill='#d0b89c',font=font)
    canvas.save(target,quality=92)


if __name__=='__main__':
    sets=json.loads((ROOT/'armour/catalog.json').read_text())['sets']
    if '--' in sys.argv:
        directory,group=sys.argv[sys.argv.index('--')+1:]
        for slug,row in sets.items():
            if row['weightClass']==group:
                render_set(slug,row,Path(directory))
    else:
        from concurrent.futures import ThreadPoolExecutor
        with TemporaryDirectory() as tmp:
            def batch(group):
                subprocess.run(['blender','-b','--factory-startup','-t','3','--python-exit-code','1',
                                '-P',__file__,'--',tmp,group],check=True)
            with ThreadPoolExecutor(max_workers=4) as pool:
                list(pool.map(batch,('cloth','leather','mail','plate')))
            sheet(sets,Path(tmp),ROOT/'review/armour-sets.jpg')
