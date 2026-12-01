"""Render the trail sack's working and harness sides from its shipping GLB."""
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))


def render_views(directory):
    import bpy
    from render_review import setup,camera,lamp,render
    scene=setup()
    bpy.ops.import_scene.gltf(filepath=str(ROOT/'player/trail-sack.glb'))
    scene.cycles.samples=24
    scene.render.film_transparent=True
    lamp((-.68,-1.25,1.45),(0,0,0),62,(1,.88,.72),1.4)
    lamp((1.10,-.68,.61),(0,0,0),34,(.76,.86,1.),1.2)
    lamp((-.45,.95,.96),(0,0,.08),60,(.98,.90,.76),1.1)
    lamp((.4,1.25,.60),(0,0,.04),22,(.76,.85,1),1.4)
    for name,eye in [('lining',(.58,-1.18,.25)),('harness',(-.72,.98,.32)),
                     ('side',(.98,-.18,.52))]:
        cam=camera(scene,eye,(0,.05,-.013))
        cam.type='ORTHO'
        cam.ortho_scale=.65
        render(scene,directory/(name+'.png'),600,640)


def assemble(directory):
    from PIL import Image,ImageDraw,ImageFont
    canvas=Image.new('RGB',(1820,680),'#262729')
    font=ImageFont.load_default_imagefont()
    draw=ImageDraw.Draw(canvas)
    for i,(name,label) in enumerate([('lining','OPEN PACK'),('harness','SHOULDER HARNESS'),
                                     ('side','OPEN SIDE POCKET')]):
        x=8+604*i
        draw.rectangle((x,8,x+599,665),fill='#363534')
        with Image.open(directory/(name+'.png')) as render:
            canvas.paste(render,(x,10),render)
        draw.text((x+20,637),label,font=font,fill='#eee1c5')
    canvas.save(ROOT/'review/trail-sack.jpg',quality=94)


if __name__=='__main__':
    if '--' in sys.argv:
        render_views(Path(sys.argv[sys.argv.index('--')+1]))
    else:
        with TemporaryDirectory() as tmp:
            subprocess.run(['blender','-b','--factory-startup','-t','5','--python-exit-code','1',
                            '-P',__file__,'--',tmp],check=True)
            assemble(Path(tmp))
