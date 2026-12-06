"""Render real round GLBs and the pistol's authored breech-open action."""
from pathlib import Path
from tempfile import TemporaryDirectory
import sys,subprocess
import bpy
from mathutils import Vector
ROOT=Path(__file__).resolve().parents[1]
def setup():
 bpy.ops.wm.read_factory_settings(use_empty=True);s=bpy.context.scene;s.render.engine='CYCLES';s.cycles.samples=8;s.cycles.use_denoising=True;s.render.resolution_x=s.render.resolution_y=420;s.world=bpy.data.worlds.new('Studio');s.world.color=(.22,.22,.22);return s
def point(o,p):o.rotation_euler=(Vector(p)-o.location).to_track_quat('-Z','Y').to_euler()
def light(center,span):
 for d,e in [((-1,-2,2),120),((1,-1,2),85),((0,2,1),100)]:
  dat=bpy.data.lights.new('light','AREA');dat.energy=e*span**2;dat.size=span*1.5;o=bpy.data.objects.new('light',dat);bpy.context.scene.collection.objects.link(o);o.location=Vector(center)+Vector(d)*span;point(o,center)
def cam(s,center,scale,direction):
 bpy.ops.object.camera_add();o=bpy.context.object;s.camera=o;o.data.type='ORTHO';o.data.ortho_scale=scale;o.location=Vector(center)+Vector(direction)*scale*2;point(o,center);light(center,scale)
def bounds():
 pts=[o.matrix_world@Vector(c) for o in bpy.context.scene.objects if o.type=='MESH' and not o.name.startswith('Icosphere') for c in o.bound_box];lo=Vector([min(v[i] for v in pts) for i in range(3)]);hi=Vector([max(v[i] for v in pts) for i in range(3)]);return lo,hi
with TemporaryDirectory(prefix='vesper-breech-') as td:
 t=Path(td)
 for n in ('plain','heavy','cinder','bile','aether'):
  s=setup();bpy.ops.import_scene.gltf(filepath=str(ROOT/'player'/f'round-{n}.glb'));lo,hi=bounds();c=(lo+hi)/2;cam(s,c,max(hi-lo)*1.55,(2,-3,1.3));s.render.filepath=str(t/(n+'.png'));bpy.ops.render.render(write_still=True)
 s=setup();bpy.ops.import_scene.gltf(filepath=str(ROOT/'assets/weapons/condemned_visage.glb'));lo,hi=bounds();center=(lo+hi)/2;cam(s,center,max(hi-lo)*1.65,(2,-3,1.0));rig=next(o for o in s.objects if o.type=='ARMATURE');action=bpy.data.actions['breech_open'];rig.animation_data.action=action;rig.animation_data.action_slot=action.slots[0]
 for track in rig.animation_data.nla_tracks:track.mute=True
 a,b=action.frame_range
 for name,fraction in [('closed',0),('mid',.5),('open',1)]:
  frame=a+(b-a)*fraction;s.frame_set(int(frame),subframe=frame%1);s.render.filepath=str(t/(name+'.png'));bpy.ops.render.render(write_still=True)
 code=r'''from PIL import Image,ImageDraw,ImageFont
from pathlib import Path
import sys
p=Path(sys.argv[1]);out=Path(sys.argv[2]);font=ImageFont.load_default_imagefont();rounds=['plain','heavy','cinder','bile','aether'];a=Image.new('RGB',(2100,450),'#242329');d=ImageDraw.Draw(a)
for i,n in enumerate(rounds):a.paste(Image.open(p/(n+'.png')).convert('RGB'),(i*420,20));d.text((i*420+8,4),n+' / actual round mesh',font=font,fill='white')
a.save(out/'review/rounds-actual.jpg',quality=93)
b=Image.new('RGB',(1260,450),'#242329');d=ImageDraw.Draw(b)
for i,n in enumerate(['closed','mid','open']):b.paste(Image.open(p/(n+'.png')).convert('RGB'),(i*420,20));d.text((i*420+8,4),'condemned_visage / '+n+' / authored frame '+str([0,10,20][i]),font=font,fill='white')
b.save(out/'review/pistol-breech-poses.jpg',quality=93)
''';subprocess.run(['python3','-c',code,str(t),str(ROOT)],check=True)
