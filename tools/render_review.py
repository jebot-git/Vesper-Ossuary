"""Render the runtime GLBs in a grid encounter and as transparent inventory art."""
from pathlib import Path
from math import radians
import bpy
from mathutils import Vector
ROOT = Path(__file__).resolve().parents[1]

def setup():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.engine = 'CYCLES'
    scene.cycles.samples = 16
    scene.cycles.use_denoising = True
    scene.world = bpy.data.worlds.new('Chapel night')
    scene.world.color = (.12,.13,.16)
    scene.render.resolution_percentage = 100
    return scene

def place(name, pos, angles=(0,0,0)):
    before = set(bpy.context.scene.objects)
    bpy.ops.import_scene.gltf(filepath=str(ROOT/'assets'/f'{name}.glb'))
    group = bpy.data.objects.new(name+' mount',None)
    roots = [o for o in set(bpy.context.scene.objects)-before if not o.parent and o.visible_get()]
    bpy.context.collection.objects.link(group)
    for obj in roots:
        obj.parent = group
    group.location = pos
    group.rotation_euler = tuple(map(radians,angles))
    bpy.context.view_layer.update()
    return group

def aim(obj,target):
    obj.rotation_euler=(Vector(target)-obj.location).to_track_quat('-Z','Y').to_euler()

def lamp(pos,target,power,color,size):
    light=bpy.data.lights.new('Bounce','AREA')
    light.energy,light.color,light.shape,light.size=power,color,'DISK',size
    obj=bpy.data.objects.new('Bounce',light)
    bpy.context.collection.objects.link(obj)
    obj.location=pos
    aim(obj,target)

def camera(scene,pos,target):
    bpy.ops.object.camera_add(location=pos)
    scene.camera=bpy.context.object
    aim(scene.camera,target)
    return scene.camera.data

def render(scene,path,w,h):
    scene.render.resolution_x,scene.render.resolution_y=w,h
    scene.render.filepath=str(path)
    bpy.ops.render.render(write_still=True)

def encounter():
    scene=setup()
    for y in range(-2,10,2):
        place('gallery_bay',(0,y,0))
    for y in (1,5,9):
        place('vigil_arch',(0,y,0))
    for x,y,angle in [(-.96,.0,90),(.96,2, -90),(-.96,4,90),(.96,6,-90)]:
        place('ward_sconce',(x,y,1.55),(0,0,angle))
        lamp((x*.77,y,1.80),(0,y+.65,1.25),22,(1,.47,.18),.18)
    place('warden',(-.03,2.05,0))
    place('offering_font',(0,7.1,0))
    place('vesper_tollfork',(.203,-1.84,1.26),(24,8,-8))
    cam=camera(scene,(0,-2.42,1.56),(0,2.1,1.31))
    cam.lens=22
    lamp((-.61,1.1,2.38),(0,2,1.28),68,(1,.74,.51),.85)
    lamp((.55,3.1,2.32),(0,2,1.2),95,(.35,.63,1),.7)
    lamp((.32,-2.25,1.96),(.16,-1.5,1.45),8,(.63,.79,1),.35)
    scene.render.image_settings.file_format='JPEG'
    render(scene,ROOT/'review/encounter.jpg',1100,700)

def icon(name, role=None):
    short=Path(name).name
    folder=Path(name).parent.name
    scene=setup()
    scene.render.film_transparent=True
    group=place(name,(0,0,0))
    if role is None and folder=='weapons':
        import json
        role=json.loads((ROOT/'review/catalog.json').read_text())[short]['role']
    if role=='ranged':
        direction=Vector((2.15,-.72,1.02))
    elif role=='melee' or name=='vesper_tollfork':
        # Rotate for a three-quarter equipment view about the real grip pivot.
        group.rotation_euler=(radians(48),radians(12),radians(-32))
        direction=Vector((.62,-2,.55))
    else:
        direction=Vector((.62,-2,.55))
    bpy.context.view_layer.update()
    deps = bpy.context.evaluated_depsgraph_get()
    meshes = [o.evaluated_get(deps) for o in group.children_recursive if o.type=='MESH' and o.visible_get()]
    points = [o.matrix_world@v.co for o in meshes for v in o.data.vertices]
    low=Vector([min(v[k] for v in points) for k in range(3)])
    high=Vector([max(v[k] for v in points) for k in range(3)])
    mid=(low+high)/2
    span=max(high-low)
    cam=camera(scene,mid+direction*span,mid)
    cam.type='ORTHO'
    rot=scene.camera.rotation_euler.to_matrix().transposed()
    projected=[rot@(p-mid) for p in points]
    limits=[(min(p[k] for p in projected),max(p[k] for p in projected)) for k in (0,1)]
    offset=Vector([sum(bounds)/2 for bounds in limits]+[0])
    scene.camera.location+=rot.transposed()@offset
    cam.ortho_scale=max(hi-lo for lo,hi in limits)*1.10
    cam.clip_start=.001
    for d,power,col in [((-.9,-1.25,1.7),84,(1,.80,.62)),((1.4,-.65,.8),53,(.67,.82,1)),((0,1.2,1.1),90,(1,.67,.40))]:
        lamp(mid+Vector(d)*span,mid,power*span**2,col,span)
    out=ROOT/('icons' if folder in ('weapons','items') or name in ('mercy_phial','lancet_key','wake_register','vesper_tollfork') else 'review/cutouts')
    out.mkdir(parents=True,exist_ok=True)
    if folder:
        out=out/folder
        out.mkdir(exist_ok=True)
    render(scene,out/f'{short}.png',320,320)
    from bpy_extras.object_utils import world_to_camera_view
    origin=world_to_camera_view(scene,scene.camera,group.matrix_world.translation)
    return {'path':str(out/f'{short}.png'),'metres_per_pixel':cam.ortho_scale/320,
            'origin':[origin.x*320,(1-origin.y)*320]}

if __name__=='__main__':
    import sys
    groups=sys.argv[sys.argv.index('--')+1:] if '--' in sys.argv else ['base','enemies','weapons','dungeon','items']
    for group in groups:
        if group=='base': encounter()
        folder=ROOT/'assets' if group=='base' else ROOT/'assets'/group
        for file in sorted(folder.glob('*.glb')):
            icon(file.relative_to(ROOT/'assets').with_suffix('').as_posix())
