import { AnimationClip, Euler, Quaternion, QuaternionKeyframeTrack } from 'three';
import { headpiece } from './armour_heads.mjs';
import { torso } from './armour_body.mjs';
import { sleeves, leggings } from './armour_limbs.mjs';
import { sides, markSide } from './armour_forms.mjs';

// Head, body and legs have dedicated workshop anchors. The arm sockets instead
// follow the tracked avatar rest frame read directly from player/rig.json.
function attach(slot,k,avatar) {
  k.parts.get('root').bone.name='Root';
  const joint=(name,parent,p,role)=>k.joint(name,parent==='Root'?'root':parent,...p,role);
  if(slot==='arms'){
    for(const s of sides){
      const n=markSide(s);
      for(const stem of ['UpperArm','Forearm','Wrist','Palm']){
        const id=stem+'.'+n;
        joint(id,avatar[id].parent,avatar[id].position,'arm'+n);
      }
    }
  }else if(slot==='legs'){
    joint('Pelvis','Root',[0,.92,0],'body');
    for(const s of sides){
      const n=markSide(s);
      joint('Thigh.'+n,'Pelvis',[s*.099,.89,0],'leg'+n);
      joint('Shin.'+n,'Thigh.'+n,[s*.105,.49,-.012],'leg'+n);
      joint('Foot.'+n,'Shin.'+n,[s*.11,.09,0],'leg'+n);
    }
  }else if(slot==='head')joint('Head','Root',[0,1.53,0],'head');
  else if(slot==='body')joint('Chest','Root',[0,1.12,0],'body');
  else throw Error('Unknown armour slot '+slot);
}

function gesture(joint,t,action) {
  const side=joint.endsWith('.L')?-1:1;
  const pulse=(1-Math.cos(2*Math.PI*t))*.5;
  const step=Math.sin(2*Math.PI*t)*side;
  if(action==='fitting_idle'){
    if(joint==='Head')return [.028*pulse,.10*Math.sin(2*Math.PI*t),0];
    if(joint==='Chest'||joint==='Pelvis')return [.018*pulse,0,.008*Math.sin(2*Math.PI*t)];
    if(joint.startsWith('UpperArm'))return [-.059*pulse,0,side*.018*pulse];
    if(joint.startsWith('Thigh'))return [.036*step,0,0];
  }
  if(action==='raise_guard'){
    if(joint==='Head')return [.097*pulse,-.09*pulse,0];
    if(joint==='Chest'||joint==='Pelvis')return [-.034*pulse,side*.055*pulse,0];
    if(joint.startsWith('UpperArm'))return [.48*pulse,-side*.28*pulse,side*.16*pulse];
    if(joint.startsWith('Forearm'))return [1.257*pulse,-side*.19*pulse,side*.17*pulse];
    if(joint.startsWith('Wrist'))return [-.14*pulse,side*.20*pulse,0];
    if(joint.startsWith('Thigh'))return [.13*pulse*side,0,-side*.028*pulse];
    if(joint.startsWith('Shin'))return [-.17*pulse,0,0];
  }
  if(action==='walk'){
    if(joint==='Head'||joint==='Chest'||joint==='Pelvis')return [.023*Math.sin(4*Math.PI*t),.055*step,0];
    if(joint.startsWith('Thigh'))return [.29*step,0,0];
    if(joint.startsWith('Shin'))return [-.34*Math.max(0,step),0,0];
    if(joint.startsWith('Foot'))return [.13*step,0,0];
    if(joint.startsWith('UpperArm'))return [-.24*step,0,0];
    if(joint.startsWith('Forearm'))return [.14*Math.max(0,-step),0,0];
  }
  return [0,0,0];
}

function fitting(k) {
  return ['fitting_idle','raise_guard','walk'].map((name,index)=>{
    const tracks=[],duration=[2.4,1.8,1.2][index], frames=Math.round(duration*30);
    for(const part of k.parts.values()) {
      if(part.role==='root')continue;
      const times=[],values=[];
      for(let j=0;j<=frames;j++){
        const e=new Euler(...gesture(part.bone.name,j/frames,name));
        times.push(j/30);values.push(...new Quaternion().setFromEuler(e).toArray());
      }
      // UUID targets preserve the OpenXR dot-suffixed joint names in the GLB.
      if(values.some(v=>Math.abs(v)>1e-5 && Math.abs(v-1)>1e-5))
        tracks.push(new QuaternionKeyframeTrack(part.bone.uuid+'.quaternion',times,values));
    }
    if(!tracks.length)throw Error('Unmoving fitting clip '+name);
    return new AnimationClip(name,duration,tracks);
  });
}

export function buildArmour(row,k) {
  const p={...row.workshop};
  // The shared atlas names its desaturated scale finish "teal".
  for(const field of ['shell','hardware','lining'])if(p[field]==='scale')p[field]='teal';
  p.heft={cloth:0,leather:.003,mail:.006,plate:.011}[p.weight_class];
  if(!Number.isFinite(p.heft))throw Error(row.id+': missing armour workshop pattern');
  const avatar=row.rig.joints;
  attach(row.slot,k,avatar);
  if(row.slot==='head')headpiece(k,p);
  if(row.slot==='body')torso(k,p);
  if(row.slot==='arms')sleeves(k,p,avatar);
  if(row.slot==='legs')leggings(k,p);
  return {clips:fitting(k)};
}
