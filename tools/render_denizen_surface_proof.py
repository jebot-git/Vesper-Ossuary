"""Render material-transfer proof from staged before/after originals.

Requires build/denizen-surface-proof/{before,after}/assets/enemies/*.glb and
matching textures. This renders canonical rigged geometry, not HD replacement.
"""
from pathlib import Path
import bpy
from mathutils import Vector
root=Path(__file__).resolve().parents[1];proof=root/'build/denizen-surface-proof';out=root/'review/denizen-surface-proof';out.mkdir(parents=True,exist_ok=True)
for slug in ('mirrorgraft','triptych_lynx'):
 for version in ('before','after'):
  bpy.ops.wm.read_factory_settings(use_empty=True);s=bpy.context.scene
  bpy.ops.import_scene.gltf(filepath=str(proof/version/'assets/enemies'/f'{slug}.glb'))
  models=[o for o in s.objects if o.type=='MESH' and o.find_armature()]
  for o in s.objects:
   if o.type=='MESH' and o not in models:o.hide_render=True
  points=[o.matrix_world@v.co for o in models for v in o.data.vertices]
  lo=Vector([min(v[i] for v in points) for i in range(3)]);hi=Vector([max(v[i] for v in points) for i in range(3)]);center=(lo+hi)*.5;span=max(hi-lo)
  s.render.engine='CYCLES';s.cycles.samples=16;s.cycles.use_denoising=True;s.render.resolution_x=s.render.resolution_y=480;s.render.resolution_percentage=100
  s.world=bpy.data.worlds.new('Studio');s.world.color=(.2,.2,.2)
  def aim(o):o.rotation_euler=(center-o.location).to_track_quat('-Z','Y').to_euler()
  data=bpy.data.cameras.new('Review');cam=bpy.data.objects.new('Review',data);s.collection.objects.link(cam);s.camera=cam;data.type='ORTHO';data.ortho_scale=span*1.32;cam.location=center+Vector((2.,-4.,1.1))*span;aim(cam)
  for delta,power in [(Vector((-2,-3,4)),500),(Vector((3,1,3)),350)]:
   light=bpy.data.lights.new('Softbox','AREA');light.energy=power*span*span;light.size=span*3;obj=bpy.data.objects.new('Softbox',light);s.collection.objects.link(obj);obj.location=center+delta*span;aim(obj)
  s.render.filepath=str(out/f'{slug}-{version}.png');bpy.ops.render.render(write_still=True)
