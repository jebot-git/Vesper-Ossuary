"""Render one exported GLB's real locomotion then attack (Blender worker)."""
import bpy,sys,math,json,hashlib,subprocess,tempfile
import numpy as np
from pathlib import Path
from mathutils import Vector
args=sys.argv[sys.argv.index('--')+1:];src=Path(args[0]).resolve();dest=Path(args[1]).resolve();slug=args[2]
FPS=8
bpy.ops.wm.read_factory_settings(use_empty=True);s=bpy.context.scene
bpy.ops.import_scene.gltf(filepath=str(src))
rigs=[o for o in s.objects if o.type=='ARMATURE'];meshes=[o for o in s.objects if o.type=='MESH' and o.find_armature()]
if len(rigs)!=1 or not meshes:raise ValueError('expected one rig and visible skinned meshes')
rig=rigs[0]
for o in s.objects:
 if o.type=='MESH' and not o.find_armature():o.hide_render=True
acts={a.name:a for a in bpy.data.actions};move=next((x for x in ('advance','procession','kimodo_procession') if x in acts),None);attack=next((x for x in acts if x.startswith('attack_')),None)
if not move or not attack:raise ValueError('missing locomotion or attack clip')
keys=[m.data.shape_keys for m in meshes if m.data.shape_keys]
def activate(name):
 action=acts[name];rig.animation_data_create();rig.animation_data.action=action
 slot=next((x for x in action.slots if x.target_id_type=='OBJECT'),None)
 if slot:rig.animation_data.action_slot=slot
 for t in rig.animation_data.nla_tracks:t.mute=True
 for key in keys:
  key.animation_data_create();ks=next((x for x in action.slots if x.target_id_type=='KEY'),None)
  key.animation_data.action=action if ks else None
  if ks:key.animation_data.action_slot=ks
  for t in key.animation_data.nla_tracks:t.mute=True
 return action
s.render.fps=24
# Freeze one camera across both clips, accounting for motion at sampled extremes.
low=Vector((1e9,1e9,1e9));high=-low;corners=[]
for clip in (move,attack):
 a=activate(clip);start,end=a.frame_range
 for k in range(7):
  frame=start+(end-start)*k/6;s.frame_set(math.floor(frame),subframe=frame%1);deps=bpy.context.evaluated_depsgraph_get()
  for obj in meshes:
   ev=obj.evaluated_get(deps)
   for corner in ev.bound_box:
    p=ev.matrix_world@Vector(corner);corners.append(p.copy())
    for j in range(3):low[j]=min(low[j],p[j]);high[j]=max(high[j],p[j])
center=(low+high)*.5;span=max(high-low)
if not .01<span<30:raise ValueError('invalid evaluated actor bounds')
s.view_settings.view_transform='Standard';s.view_settings.exposure=.8
s.render.engine='CYCLES';s.cycles.samples=3;s.cycles.use_denoising=True
s.render.resolution_x=256;s.render.resolution_y=256;s.render.resolution_percentage=100
s.render.image_settings.file_format='PNG';s.render.film_transparent=False
s.world=bpy.data.worlds.new('Review studio');s.world.color=(.19,.19,.19)
def aim(o):o.rotation_euler=(center-o.location).to_track_quat('-Z','Y').to_euler()
camdata=bpy.data.cameras.new('Review camera');cam=bpy.data.objects.new('Review camera',camdata);s.collection.objects.link(cam);s.camera=cam;camdata.type='ORTHO';cam.location=center+Vector((2.8,-4.,1.1))*span;aim(cam)
# Fit the projected animated geometry, not the longest world-space depth.
right=cam.rotation_euler.to_quaternion()@Vector((1,0,0));up=cam.rotation_euler.to_quaternion()@Vector((0,1,0))
xs=[(p-center).dot(right) for p in corners];ys=[(p-center).dot(up) for p in corners]
center+=right*((min(xs)+max(xs))*.5)+up*((min(ys)+max(ys))*.5)
cam.location=center+Vector((2.8,-4.,1.1))*span;aim(cam)
camdata.ortho_scale=max(max(xs)-min(xs),max(ys)-min(ys))*1.04
for offset,power in [(Vector((-2.,-3.,4.)),450),(Vector((3.,1.,3.)),350)]:
 light=bpy.data.lights.new('Review light','AREA');light.energy=power*span*span;light.size=span*3;o=bpy.data.objects.new('Review light',light);s.collection.objects.link(o);o.location=center+offset*span;aim(o)
dest.mkdir(parents=True,exist_ok=True);metadata=[]
with tempfile.TemporaryDirectory(prefix='vesper-gallery-') as tmpdir:
 tmp=Path(tmpdir);index=0
 for clip in (move,attack):
  action=activate(clip);start,end=map(float,action.frame_range);duration=(end-start)/24
  count=max(2,math.ceil(duration*FPS));first=index
  # Evidence that the selected action actually changes evaluated geometry.
  snapshots=[]
  for at in (start,(start+end)*.5):
   s.frame_set(math.floor(at),subframe=at%1);deps=bpy.context.evaluated_depsgraph_get();points=[]
   for obj in meshes:
    ev=obj.evaluated_get(deps);me=ev.to_mesh();xyz=np.empty(len(me.vertices)*3,dtype=np.float32);me.vertices.foreach_get('co',xyz)
    matrix=np.array(ev.matrix_world,dtype=np.float32);points.append(xyz.reshape(-1,3)@matrix[:3,:3].T+matrix[:3,3]);ev.to_mesh_clear()
   snapshots.append(np.concatenate(points))
  displacement=np.linalg.norm(snapshots[1]-snapshots[0],axis=1)
  motion={'midpoint_vs_start_p50_m':float(np.percentile(displacement,50)),
          'midpoint_vs_start_p95_m':float(np.percentile(displacement,95)),
          'midpoint_vs_start_max_m':float(np.max(displacement))}
  for i in range(count):
   frame=min(end,start+i*24/FPS);s.frame_set(math.floor(frame),subframe=frame%1)
   s.render.filepath=str(tmp/f'{index:04d}.png');bpy.ops.render.render(write_still=True);index+=1
  metadata.append({'clip':clip,'source_start_frame':start,'source_end_frame':end,'source_fps':24,'source_duration_seconds':duration,'video_start_seconds':first/FPS,'video_duration_seconds':count/FPS,'frames':count,'motion':motion})
 output=dest/(slug+'.tmp.mp4')
 subprocess.run(['ffmpeg','-v','error','-y','-framerate',str(FPS),'-i',str(tmp/'%04d.png'),'-c:v','libx264','-pix_fmt','yuv420p','-crf','20','-movflags','+faststart',str(output)],check=True)
 output.replace(dest/(slug+'.mp4'))
record={'render_version':2,'slug':slug,'source':str(src.relative_to(Path(__file__).resolve().parents[1])),'source_sha256':hashlib.sha256(src.read_bytes()).hexdigest(),'video':slug+'.mp4','fps':FPS,'width':256,'height':256,'clips':metadata,'camera':'fixed 3/4; both actions projected-bounds fitted','render_engine':'Cycles; imported glTF atlas and vertex-color shader','status':'prototype animation; not runtime or anatomical approval'}
(dest/(slug+'.json')).write_text(json.dumps(record,indent=2)+'\n')
print('GALLERY_DONE',slug,json.dumps(metadata),flush=True)
