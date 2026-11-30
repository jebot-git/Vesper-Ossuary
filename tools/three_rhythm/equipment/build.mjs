import { mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { Scene } from 'three';
import { GLTFExporter } from 'three/addons/exporters/GLTFExporter.js';
import { addAtlases } from '../gltf.mjs';
import { Kit } from '../remodel/kit.mjs';
import { equipmentTiles, paintAtlases } from '../remodel/surfaces.mjs';
import { buildItem } from './items.mjs';

const [source,out]=process.argv.slice(2);
const rows=JSON.parse(readFileSync(source));
for(const subdir of ['textures','models'])mkdirSync(join(out,subdir),{recursive:true});
paintAtlases(join(out,'textures'),equipmentTiles);
const assets=[],exporter=new GLTFExporter();
for(const row of rows){
  const k=new Kit(row.tints,equipmentTiles);
  let result;
  if(row.category==='item')result=buildItem(row,k);
  else if(row.category==='armour')result=(await import('./armour.mjs')).buildArmour(row,k);
  else result=(await import('./weapons.mjs')).buildWeapon(row,k);
  const {extras,clips}=result;
  const mesh=k.mesh(), bone=k.parts.get('root').bone;
  const scene=new Scene();
  // Export the bind root as a scene root. All four wardrobe slots can then
  // share the avatar's exact joint hierarchy, including its parentless Root.
  scene.add(mesh,bone);
  const triangles=mesh.geometry.index.count/3;
  if(triangles>row.cap)throw Error(row.id+' exceeds '+row.cap+' at '+triangles);
  const serialized=await exporter.parseAsync(scene,{binary:true,animations:clips,onlyVisible:false});
  const file='models/'+row.id+'.glb';
  writeFileSync(join(out,file),addAtlases(serialized,{meshExtras:extras,explicitBinds:true}));
  const record={id:row.id,name:row.name,category:row.category,file,triangles,triangle_cap:row.cap,
    clips:clips.map(c=>c.name).sort(),original:row.original,hdProjectionSHA256:row.hdProjectionSHA256};
  if(row.category==='armour')Object.assign(record,{setId:row.setId,slot:row.slot,setName:row.recipe.name,
      emblem:row.recipe.emblem,weightClass:row.recipe.weightClass,...row.balance?.pieces?.[row.slot]});
  if(row.profile)Object.assign(record,{family:row.profile.family,grip:row.profile.grip,supportGrip:row.profile.supportGrip});
  assets.push(record);
}
writeFileSync(join(out,'manifest.json'),JSON.stringify({version:1,assets},null,2)+'\n');
