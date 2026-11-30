import * as T from 'three';
import {Weapon} from './weapon_form.mjs';
import {sculptMelee} from './weapon_melee.mjs';
import {sculptRanged} from './weapon_ranged.mjs';

// Accent values at the production action events. Between knots, fittings
// accelerate and settle. The final breech pose remains latched for reloading.
const actions={
  strike:[[0,0],[3,-.16],[6,1],[10,-.35],[14,.13],[18,0]],
  guard_impact:[[0,0],[2,-.75],[5,.41],[8,-.13],[12,0]],
  counter:[[0,0],[4,-.40],[7,1.26],[12,-.47],[16,.2],[21,0]],
  fire:[[0,0],[2,-.12],[3,1],[6,.64],[10,-.13],[15,0]],
  intercept:[[0,0],[2,-.8],[6,-.55],[12,-.55],[15,-.32],[18,0]],
  riposte:[[0,0],[2,-.55],[4,1.25],[8,.7],[12,-.19],[18,0]],
  rearm:[[0,0],[6,-.41],[13,-.79],[17,-.45],[18,.23],[22,-.05],[24,0]],
  breech_open:[[0,0],[3,0],[20,1]],
};

function response(name,clip,strength,frame){
  if(clip==='breech_open')return name==='Cylinder'?{p:[-.079*strength,-.050*strength,.005*Math.min(1,frame/3)]}:null;
  if(name==='OrganRank')return {p:[0,-.002*strength,.018*strength]};
  if(name==='Lever')return clip==='rearm'?{r:[strength*.69,0,0]}:null;
  if(name==='Cylinder')return {r:[0,0,strength*.14],p:[0,0,strength*.003]};
  // The bow tips, string, and nock translate together to preserve their
  // attachments throughout the firing, catch, return and rearm accents.
  if(name.startsWith('Wing.')||name==='StringNotch')return {p:[0,0,.018*strength]};
  if(name.startsWith('Pleat')||name==='BellowsLip'){
    const index=name==='BellowsLip'?5:Number(name.slice(5));
    return {p:[0,0,.004*(index+1)*strength]};
  }
  if(name.startsWith('FanLeaf'))return {r:[0,0,Number(name.slice(7))*.0014*strength]};
  if(name.startsWith('BraidBead')||name==='LanternGlass'||name==='SwingLink'||name.includes('Censer'))
    return {r:[strength*.17,0,strength*.20],p:[0,strength*.002,0]};
  if(name==='ProcessionPennon')return {r:[strength*.15,strength*.32,0]};
  if(name.includes('Dial')||name.includes('Orbit')||name.includes('Clock')||name.includes('Minute')||name==='RoseTracery')
    return {r:[0,0,.27*strength]};
  if(name.includes('Slide')||name.includes('Spindle')||name.includes('Chimes')||name.includes('Horn')||name==='OracleTablets')
    return {p:[0,0,.016*strength],r:[0,0,strength*.025]};
  return {r:[.08*strength,.039*strength,.065*strength],p:[.002*strength,-.002*strength,.005*strength]};
}

function animate(row,k){
  return row.clips.map(clip=>{
    const keys=actions[clip];
    if(!keys)throw Error('Missing weapon action '+clip);
    const tracks=[];
    for(const [name,part] of k.parts){
      if(name==='root')continue;
      const turns=[],moves=[],times=[];
      for(let f=0;f<=keys.at(-1)[0];++f){
        const j=keys.findIndex(([frame])=>frame>=f);
        const [start,a]=keys[Math.max(0,j-1)],[end,b]=keys[j];
        const t=start===end?0:(f-start)/(end-start);
        let e=a+(b-a)*t*t*(3-2*t);
        if(name==='Lever'&&clip==='rearm')e=Math.sin(Math.PI*f/24)**2;
        const v=response(name,clip,e,f);
        if(!v)break;
        times.push(f/30);
        if(v.p)moves.push(...part.bone.position.toArray().map((x,i)=>x+v.p[i]));
        if(v.r)turns.push(...new T.Quaternion().setFromEuler(new T.Euler(...v.r)).toArray());
      }
      if(turns.length)tracks.push(new T.QuaternionKeyframeTrack(part.bone.uuid+'.quaternion',times,turns));
      if(moves.length)tracks.push(new T.VectorKeyframeTrack(part.bone.uuid+'.position',times,moves));
    }
    if(!tracks.length)throw Error(row.id+' missing moving surface for '+clip);
    return new T.AnimationClip(clip,keys.at(-1)[0]/30,tracks);
  });
}

export function buildWeapon(row,k){
  k.parts.get('root').bone.name='Grip';
  for(const [name,pivot] of Object.entries(row.joints)){
    if(name!=='Grip')k.joint(name,'root',...pivot,'weapon');
  }
  const w=new Weapon(k,row);
  if(row.profile.strikeFace)sculptMelee(w);else sculptRanged(w);
  for(const [name] of k.parts){
    if(!k.pieces.some(p=>p.b===name))throw Error(row.id+' has an empty '+name+' joint');
  }
  return {clips:animate(row,k),extras:{vesperCombat:row.profile}};
}
