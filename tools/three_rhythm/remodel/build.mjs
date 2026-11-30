import { GLTFExporter } from 'three/addons/exporters/GLTFExporter.js';
import { readFileSync,writeFileSync,mkdirSync } from 'node:fs';
import { join } from 'node:path';
import { denizenBindings } from './denizen_bindings.mjs';
import { beastOrSpecialBindings } from './bindings.mjs';
import { Kit } from './kit.mjs';
import { paintAtlases } from './surfaces.mjs';
import { animate } from './motion.mjs';
import { buildSpecial } from './specials.mjs';
import { buildDenizen } from './denizens.mjs';
import { buildBeast } from './beasts.mjs';

import { addAtlases } from '../gltf.mjs';

function socketBones(k,record){
  const names=new Set(Object.values(record.socketNames));
  const mapped={head:'cranium',body:'thorax',...beastOrSpecialBindings[record.id],...denizenBindings[record.id]};
  const assigned=new Map();
  for(const name of names){
    const key=mapped[name]??name,part=k.parts.get(key);
    if(!part||!k.pieces.some(piece=>piece.b===key)||[...assigned.values()].includes(part)){
      throw Error(record.id+' needs a distinct weighted socket for '+name+' on '+key);
    }
    assigned.set(name,part);
  }
  // Prefix authored internal names to avoid a collision with a socket alias.
  for(const p of k.parts.values())p.bone.name='Rig_'+p.bone.name;
  for(const [name,p] of assigned)p.bone.name=name;
  return assigned;
}

const [input,out]=process.argv.slice(2);
const {records,curves}=JSON.parse(readFileSync(input));
for(const dir of ['models','textures'])mkdirSync(join(out,dir),{recursive:true});
paintAtlases(join(out,'textures'));
const actors=[],exporter=new GLTFExporter();
for(const r of records){
  const k=new Kit(r.tints);
  if(!buildSpecial(r.id,k)&&!buildDenizen(r.id,k)&&!buildBeast(r.id,k))throw Error('No recipe for '+r.id);
  const mesh=k.mesh(r.height,r.floor);
  socketBones(k,r);
  const clips=animate(k,r,curves);
  const bytes=await exporter.parseAsync(mesh,{binary:true,animations:clips,onlyVisible:false});
  const triangles=mesh.geometry.index.count/3;
  if(triangles>r.cap)throw Error(r.id+' over budget '+triangles);
  const rig=Object.fromEntries(Array.from(k.parts,([key,p])=>[key,{joint:p.bone.name,role:p.role}]));
  const file='models/'+r.id+'.glb';
  writeFileSync(join(out,file),addAtlases(bytes));
  actors.push({id:r.id,name:r.name,file,role:r.role,height:r.height,triangles,triangle_cap:r.cap,joints:k.parts.size,
    clips:r.clips,rig,socketNames:r.socketNames,hdDonorSHA256:r.donor??null});
}
writeFileSync(join(out,'manifest.json'),JSON.stringify({version:1,actors},null,2)+'\n');
