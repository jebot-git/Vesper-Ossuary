"""Render the 24 standard weapon GLBs with a common orthographic scale per class.

Run: python3 tools/render_weapon_gallery.py [--class swords|polearms|pistols|rifles]
The Blender worker imports the canonical GLB and its referenced shared atlas;
no game assets or optional HD files are changed. Cards and sheets include slugs
and source hashes in manifest.json.
"""
from pathlib import Path
import argparse,hashlib,html,json,math,os,subprocess,sys,tempfile
ROOT=Path(__file__).resolve().parents[1];OUT=ROOT/'review/weapon-gallery'
sys.path.insert(0,str(ROOT))
from library.equipment_selection import SWORDS,POLEARMS,PISTOLS,RIFLES
GROUPS={'swords':sorted(SWORDS),'polearms':sorted(POLEARMS),'pistols':sorted(PISTOLS),'rifles':sorted(RIFLES)}
def sha(path):return hashlib.sha256(path.read_bytes()).hexdigest()

def worker(group,dest):
 import bpy
 from mathutils import Vector
 from math import radians
 paths=[ROOT/'assets/weapons'/f'{slug}.glb' for slug in GROUPS[group]]
 direction=Vector((.62,-2,.55) if group in ('swords','polearms') else (2.15,-.72,1.02)).normalized()
 def load(path):
  bpy.ops.wm.read_factory_settings(use_empty=True);scene=bpy.context.scene
  bpy.ops.import_scene.gltf(filepath=str(path));rig=next(o for o in scene.objects if o.type=='ARMATURE');rig.data.pose_position='REST'
  if rig.animation_data:rig.animation_data_clear()
  models=[o for o in scene.objects if o.type=='MESH' and o.find_armature()==rig]
  if not models:raise ValueError('no skinned weapon: '+str(path))
  mount=bpy.data.objects.new('ReviewMount',None);scene.collection.objects.link(mount)
  for o in list(scene.objects):
   if o!=mount and o.parent is None:o.parent=mount
  if group in ('swords','polearms'):mount.rotation_euler=tuple(map(radians,(48,12,-32)))
  bpy.context.view_layer.update();deps=bpy.context.evaluated_depsgraph_get()
  pts=[o.matrix_world@v.co for obj in models for o in [obj.evaluated_get(deps)] for v in o.data.vertices]
  lo=Vector([min(p[i] for p in pts) for i in range(3)]);hi=Vector([max(p[i] for p in pts) for i in range(3)]);mid=(lo+hi)*.5
  rot=(-direction).to_track_quat('-Z','Y').to_matrix().transposed();project=[rot@(p-mid) for p in pts]
  spans=[max(p[i] for p in project)-min(p[i] for p in project) for i in (0,1)]
  shift=rot.transposed()@Vector(((max(p.x for p in project)+min(p.x for p in project))*.5,(max(p.y for p in project)+min(p.y for p in project))*.5,0))
  return scene,mid+shift,max(spans[0],spans[1]*(1100/660))
 scale=max(load(p)[2] for p in paths)*1.20
 (Path(dest)/'scale.json').write_text(json.dumps({'orthographic_scale_m':scale})+'\n')
 for slug,path in zip(GROUPS[group],paths):
  scene,mid,_=load(path);scene.render.engine='CYCLES';scene.cycles.samples=16;scene.cycles.use_denoising=True;scene.render.threads_mode='FIXED';scene.render.threads=4
  scene.render.resolution_x=1100;scene.render.resolution_y=660;scene.render.resolution_percentage=100;scene.render.image_settings.file_format='PNG';scene.render.film_transparent=True
  scene.world=bpy.data.worlds.new('Gallery ambient');scene.world.color=(.21,.21,.21)
  bpy.ops.object.camera_add();cam=bpy.context.object;scene.camera=cam;cam.data.type='ORTHO';cam.data.ortho_scale=scale;cam.data.clip_start=.001;cam.location=mid+direction*scale*2;cam.rotation_euler=(mid-cam.location).to_track_quat('-Z','Y').to_euler()
  for vector,power,color in [((-.9,-1.25,1.7),100,(1,.83,.68)),((1.4,-.65,.8),75,(.72,.84,1)),((0,1.2,1.1),95,(1,.72,.48))]:
   data=bpy.data.lights.new('Gallery softbox','AREA');data.energy=power*scale*scale;data.color=color;data.size=scale
   obj=bpy.data.objects.new('Gallery softbox',data);scene.collection.objects.link(obj);obj.location=mid+Vector(vector)*scale;obj.rotation_euler=(mid-obj.location).to_track_quat('-Z','Y').to_euler()
  scene.render.filepath=str(Path(dest)/f'{slug}.png');bpy.ops.render.render(write_still=True);print('WEAPON_RENDER',group,slug,scale,flush=True)

def text_large(image,xy,text,colour,scale=2):
 from PIL import Image,ImageDraw,ImageFont
 font=ImageFont.load_default_imagefont();box=font.getbbox(text);layer=Image.new('RGBA',(max(1,box[2]+3),max(1,box[3]+4)));ImageDraw.Draw(layer).text((1,0),text,font=font,fill=colour);image.alpha_composite(layer.resize((layer.width*scale,layer.height*scale),Image.Resampling.NEAREST),xy)

def assemble(group,temp):
 from PIL import Image,ImageDraw
 catalog=json.loads((ROOT/'review/catalog.json').read_text());OUT.mkdir(parents=True,exist_ok=True);records={}
 for slug in GROUPS[group]:
  raw=Image.open(Path(temp)/f'{slug}.png').convert('RGBA');card=Image.new('RGBA',raw.size,'#211e24');card.alpha_composite(raw)
  text_large(card,(25,18),catalog[slug]['name'].upper(),'#f2dbc2',3);text_large(card,(27,58),group.upper()+'  /  STANDARD MODEL','#beaa91',2)
  card.convert('RGB').save(OUT/f'{slug}.jpg',quality=94,subsampling=0)
  src=ROOT/'assets/weapons'/f'{slug}.glb';records[slug]={'class':group,'name':catalog[slug]['name'],'image':f'{slug}.jpg','source':src.relative_to(ROOT).as_posix(),'source_sha256':sha(src),'image_sha256':sha(OUT/f'{slug}.jpg'),'orthographic_scale_m':json.loads((Path(temp)/'scale.json').read_text())['orthographic_scale_m']}
 sheet=Image.new('RGB',(2200,1980),'#211e24')
 for i,slug in enumerate(GROUPS[group]):
  with Image.open(OUT/f'{slug}.jpg') as im:sheet.paste(im,((i%2)*1100,(i//2)*660))
 sheet.save(OUT/f'{group}.jpg',quality=94,subsampling=0)
 partial=OUT/f'.{group}.json';partial.write_text(json.dumps(records,indent=2)+'\n')

def index():
 previous=OUT/'manifest.json'
 records=json.loads(previous.read_text())['models'] if previous.exists() else {}
 for group in GROUPS:
  path=OUT/f'.{group}.json'
  if path.exists():records.update(json.loads(path.read_text()))
 manifest={'standard_only':True,'atlas':'textures/ward_detail.png','atlas_sha256':sha(ROOT/'textures/ward_detail.png'),'orm_atlas':'textures/ward_orm.png','orm_atlas_sha256':sha(ROOT/'textures/ward_orm.png'),'models':records};(OUT/'manifest.json').write_text(json.dumps(manifest,indent=2)+'\n')
 sections=[]
 for group in GROUPS:
  rows=[v for v in records.values() if v['class']==group]
  if rows:sections.append('<h2>'+group.title()+'</h2><p><a href="'+group+'.jpg">Full class sheet</a></p><div class="grid">'+''.join('<a href="'+html.escape(x['image'])+'"><img loading="lazy" src="'+html.escape(x['image'])+'" alt="'+html.escape(x['name'])+'"><span>'+html.escape(x['name'])+'</span></a>' for x in rows)+'</div>')
 (OUT/'index.html').write_text('<!doctype html><meta charset="utf-8"><meta name="viewport" content="width=device-width"><title>Vesper weapon gallery</title><style>body{background:#17151b;color:#eee2d0;font:16px sans-serif;margin:2rem}a{color:#dfc09b}.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(280px,1fr));gap:1rem}img{width:100%;display:block}.grid a{background:#211e24;padding:.5rem;text-decoration:none}.grid span{display:block;padding:.5rem}</style><h1>Standard weapon gallery</h1><p>Canonical GLBs, shared atlas. Click any image to view it at full size.</p>'+''.join(sections))

 if set(records)=={slug for slugs in GROUPS.values() for slug in slugs}:
  from zipfile import ZIP_DEFLATED,ZipFile
  archive=OUT.with_suffix('.zip')
  temporary=archive.with_suffix('.tmp')
  with ZipFile(temporary,'w',ZIP_DEFLATED,compresslevel=4) as output:
   names=['index.html','manifest.json',*(group+'.jpg' for group in GROUPS),
          *(slug+'.jpg' for slugs in GROUPS.values() for slug in slugs)]
   for name in names:
    output.write(OUT/name,OUT.name+'/'+name)
  temporary.replace(archive)

if __name__=='__main__':
 if '--worker' in sys.argv:
  i=sys.argv.index('--worker');worker(sys.argv[i+1],sys.argv[i+2]);raise SystemExit
 parser=argparse.ArgumentParser();parser.add_argument('--class',dest='group',choices=list(GROUPS));args=parser.parse_args()
 for group in [args.group] if args.group else GROUPS:
  with tempfile.TemporaryDirectory(prefix='vesper-weapons-') as temp:
   subprocess.run(['blender','-b','-t','4','--python-exit-code','1','--python',str(Path(__file__).resolve()),'--','--worker',group,temp],cwd=ROOT,check=True)
   assemble(group,temp)
 index()
