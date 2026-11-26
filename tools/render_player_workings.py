"""Review four shipping weapon mechanisms with their tracked grips held still."""
from math import radians
from pathlib import Path
from tempfile import TemporaryDirectory
import json
import subprocess
import sys

import bpy
from mathutils import Vector

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
from preview_rig import ClipPlayer
from render_review import setup, place, camera, lamp, render

PANELS=[
    ('monastic_fan','Fan leaves',(-.86,.56),(.34,-1,.72)),
    ('merchant_scales','Balance pan',(.86,.56),(.45,-1,.75)),
    ('rag_herald','Bow wings and string',(-.86,-.61),(1.1,-.58,1.2)),
    ('vesper_bellows','Bellows pleats',(.86,-.61),(1.5,-.55,.85)),
]


def label(x,z,size):
    curve=bpy.data.curves.new('Legend','FONT')
    curve.align_x='CENTER'
    curve.size=size
    obj=bpy.data.objects.new('Legend',curve)
    bpy.context.scene.collection.objects.link(obj)
    obj.location=(x,-1,z)
    obj.rotation_euler.x=radians(90)
    mat=bpy.data.materials.get('Legend ink')
    if mat is None:
        mat=bpy.data.materials.new('Legend ink')
        mat.use_nodes=True
        nodes=mat.node_tree.nodes
        glow=nodes.new('ShaderNodeEmission')
        glow.inputs['Color'].default_value=(.96,.84,.63,1)
        mat.node_tree.links.new(glow.outputs[0],nodes.get('Material Output').inputs['Surface'])
    curve.materials.append(mat)
    return curve


def main():
    doc=json.loads((ROOT/'combat/player-weapons.json').read_text())
    catalog=json.loads((ROOT/'review/catalog.json').read_text())
    scene=setup()
    scene.cycles.samples=5
    scene.render.fps=30
    scene.world.color=(.028,.025,.032)
    cam=camera(scene,(0,-6,0),(0,0,0))
    cam.type='ORTHO'
    cam.ortho_scale=3.50
    records=[]
    for slug,part,(x,z),direction in PANELS:
        record=doc['weapons'][slug]
        mount=place('weapons/'+slug,(0,0,0))
        clock=ClipPlayer(mount)
        mount.rotation_mode='QUATERNION'
        view=Vector(direction).to_track_quat('Z','Y')
        mount.rotation_quaternion=scene.camera.rotation_euler.to_quaternion()@view.inverted()
        bpy.context.view_layer.update()
        mesh=next(o for o in clock.rig.children if o.type=='MESH')
        points=[mesh.matrix_world@v.co for v in mesh.data.vertices]
        lo,hi=(Vector([op(p[k] for p in points) for k in range(3)]) for op in (min,max))
        scale=min(1.53/(hi.x-lo.x),.83/(hi.z-lo.z))
        mount.scale=(scale,)*3
        mount.location=Vector((x,0,z+.04))-(hi+lo)*(.5*scale)
        name=label(x,z-.45,.086)
        name.body=catalog[slug]['name'].replace('’',"'")
        states=list(record['actions'].values())
        records.append((clock,states,label(x,z-.545,.064),part))
    lamp((-2,-2,3),(0,0,0),370,(1,.81,.63),2.3)
    lamp((2,-1,1),(0,0,0),220,(.66,.81,1),1.9)
    lamp((0,1,2.8),(0,0,0),320,(1,.81,.6),2)
    with TemporaryDirectory() as tmp:
        dest=Path(tmp)
        stop=max(sum(a['durationFrames'] for a in states) for _,states,_,_ in records)
        for index,tick in enumerate(range(0,stop+1,2)):
            for clock,states,caption,part in records:
                frame=tick
                for action in states:
                    if frame<action['durationFrames']:
                        break
                    frame-=action['durationFrames']
                else:
                    action=states[-1]
                    frame=action['durationFrames']
                clock.sample(action['clip'],frame)
                caption.body=part+'  /  '+action['clip'].replace('_',' ')
            render(scene,dest/f'{index:03}.png',704,500)
        subprocess.run(['ffmpeg','-v','error','-y','-framerate','15','-i',str(dest/'%03d.png'),
                        '-c:v','libwebp_anim','-quality','86','-loop','0',
                        str(ROOT/'review/player-workings.webp')],check=True)

if __name__=='__main__':
    main()
