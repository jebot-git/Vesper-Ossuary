"""Render fixed-camera crops of the original articulated creature fittings."""
import sys
from pathlib import Path
import bpy
from mathutils import Vector

root, out = (Path(v).resolve() for v in sys.argv[sys.argv.index('--')+1:])
out.mkdir(parents=True,exist_ok=True)
# Authoring coordinates, in metres. Each comparison uses the same cameras.
shots = {
    'bridle_hound': ((.18,-.18,.92),(1.8,-.75,.85),.96),
    'window_moth': ((.37,0,1.11),(.06,-2.7,.26),1.03),
    'font_hydra': ((0,0,.34),(.56,-2.1,.55),1.10),
    'wax_arbitrator': ((0,-.06,1.38),(.50,-2.7,.28),.72),
}
for slug,(look,direction,width) in shots.items():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene=bpy.context.scene
    bpy.ops.import_scene.gltf(filepath=str(root/'assets/enemies'/(slug+'.glb')))
    for ob in scene.objects:
        if ob.type=='ARMATURE':
            ob.data.pose_position='REST'
        elif ob.type=='MESH' and not ob.find_armature():
            ob.hide_render=True
    target=Vector(look)
    def orient(obj):
        obj.rotation_euler=(target-obj.location).to_track_quat('-Z','Y').to_euler()
    camera=bpy.data.cameras.new('Fitting study')
    camera.type='ORTHO'
    camera.ortho_scale=width
    cam=bpy.data.objects.new('Fitting study',camera)
    scene.collection.objects.link(cam)
    cam.location=target+Vector(direction)
    orient(cam)
    scene.camera=cam
    for offset,energy,colour in [((1,-2,2),105,(1,.9,.76)),((-2,-1,1),66,(.78,.85,1)),((.4,1.4,1),68,(1,.83,.65))]:
        light=bpy.data.lights.new('Softbox','AREA')
        light.energy=energy
        light.color=colour
        light.shape='DISK'
        light.size=2
        ob=bpy.data.objects.new('Softbox',light)
        scene.collection.objects.link(ob)
        ob.location=target+Vector(offset)
        orient(ob)
    scene.world=bpy.data.worlds.new('Slate')
    scene.world.color=(.26,.25,.25)
    scene.render.engine='CYCLES'
    scene.cycles.samples=10
    scene.cycles.use_denoising=True
    scene.render.resolution_percentage=100
    scene.render.resolution_x=420
    scene.render.resolution_y=320
    scene.render.image_settings.file_format='PNG'
    scene.render.filepath=str(out/(slug+'.png'))
    bpy.ops.render.render(write_still=True)
