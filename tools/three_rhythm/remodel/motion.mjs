import { AnimationClip, Euler, Quaternion, QuaternionKeyframeTrack } from 'three';

const tau=2*Math.PI;
const lerp=(a,b,t)=>a+(b-a)*t;
function curve(values,t){
  const x=Math.min(1,Math.max(0,t))*(values.length-1),i=Math.floor(x);
  return lerp(values[i],values[Math.min(i+1,values.length-1)],x-i);
}
export function contactWindow(clip) {
  const name = clip.replace(/^rupture_/, '');
  if (name.startsWith('attack')) return [28, 32];
  if (name === 'counter') return [20, 22];
  return null;
}

function strike(t,brace,counter=false){
  const [first,last]=contactWindow(counter?'counter':'attack');
  const tell=counter?15:24,end=counter?36:48;
  const frame=t*end;
  if(frame<tell)return -.48*curve(brace,frame/tell);
  if(frame<first)return lerp(-.48,1,(frame-tell)/(first-tell));
  if(frame<=last)return 1-.06*(frame-first)/(last-first);
  return .94*(1-Math.sin(Math.PI*.5*(frame-last)/(end-last)));
}

function pose(name,part,t,action,curves,id){
  const role=part.role,side=role.endsWith('L')?-1:1;
  const h=part.world.z, phase=Math.sin(t*tau), beat=Math.sin(t*tau*2);
  const breathe=(1-Math.cos(t*tau))*.5;
  const injured=name.startsWith('rupture_');
  if(injured)name=name.slice(8);
  const arm=role.startsWith('arm'),leg=role.startsWith('leg'),wing=role.startsWith('wing');
  const head=role==='head',jaw=role==='jaw',body=role==='body',tail=role==='tail',tool=role==='weapon';
  if(role==='fixed'||role==='root')return [0,0,0];
  let x=0,y=0,z=0;
  if(name==='advance'||name==='procession'){
    const step=phase*side*(h<-.08?-1:1);
    x=leg ? 0.40*step:arm||tool?-.25*step:body ? 0.045*beat:head ? 0.07*beat:0;
    z=wing?side*.50*phase:body ? 0.05*curve(curves.sway,t):0;
    y=tail ? 0.40*phase:role==='ornament'?.07*phase:0;
  }else if(name.startsWith('attack')||name==='counter'||name==='knell'||name==='omen'){
    const tell=name==='omen'||name==='knell';
    let a=tell?-.7*breathe:name==='counter'?-.66*strike(t,curves.brace,true):strike(t,curves.brace);
    if(injured)a*=.72;
    const sweep=action==='sweep',crush=action==='crush',tackle=action==='tackle',thrust=action==='thrust';
    if(body){x=(tackle ? 0.44:crush ? 0.25:.14)*a;y=(sweep ? 0.44:.10)*a;}
    if(head){x=(tackle ? 0.48:thrust ? 0.36:-.19)*a;y=(sweep?-.28:.08)*a;}
    if(arm||tool){x=(crush?-1.10:thrust?-.9:-.43)*a;y=(sweep ? 0.95:.18)*a;z=side*.23*a;}
    if(jaw)x=.67*a;
    if(leg)x=side*.13*a;
    if(wing)z=side*.64*a;
    if(tail)y=.58*a;
    if(role==='ornament')z=.19*a;
  }else if(name==='fold'||name==='dodge'||name==='stagger'){
    const a=breathe*(name==='stagger'?-1:1);
    x=(jaw ? 0.45:arm||tool?-.40:leg ? 0.23:head?-.21:body ? 0.19:.05)*a;
    z=(wing?side*.82:body?-.25:tail ? 0.29:0)*a;
  }else{
    x=(jaw ? 0.085:head ? 0.055:body ? 0.032:arm||tool ? 0.035:.018)*breathe;
    z=wing?side*.19*phase:tail ? 0.12*phase:0;
  }
  if(injured){z+=(leg||body ? 0.12:arm ? 0.09:.03)*breathe; x+=side*.048*beat;}
  if(id==='widows_oculus'){
    if(role==='jaw'||role==='weapon')return [(role==='jaw'?-1:1)*breathe*(name==='idle'?.14:.96),0,0];
    if(head)return [0,.14*phase,0];
  }
  if(id==='mimic'&&jaw)x=-Math.abs(x)*2.4;
  return [x,y,z];
}

export function animate(k,record,curves){
  return record.clips.map(name=>{
    const frames=name.startsWith('attack')||name==='rupture_attack'?48:
      ['counter','rupture_counter','stagger'].includes(name)?36:30;
    const tracks=[];
    for(const part of k.parts.values()){
      if(['root','fixed'].includes(part.role))continue;
      const times=[],values=[];
      for(let frame=0;frame<=frames;frame+=2){
        times.push(frame/30);
        // Closed takes have identical rest endpoints; an even number of samples
        // also preserves the attack's frame-28 contact key.
        const angles=frame===0||frame===frames?[0,0,0]:pose(name,part,frame/frames,record.action,curves,record.id);
        values.push(...new Quaternion().setFromEuler(new Euler(...angles)).toArray());
      }
      if(values.some((v,i)=>i%4!==3&&Math.abs(v)>.0001))
        tracks.push(new QuaternionKeyframeTrack(part.bone.uuid+'.quaternion',times,values));
    }
    if(!tracks.length)throw Error(record.id+' has empty animation '+name);
    return new AnimationClip(name,frames/30,tracks);
  });
}
