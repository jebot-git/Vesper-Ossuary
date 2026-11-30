import {add,mix,mul} from './weapon_form.mjs';

const swords={
  vestry_shard:['glass',.047,.05],twilight_shear:['steel',.058,.12],
  pallid_moon:['bone',.067,-.12],sainted_sabre:['steel',.036,-.05],
  hourhand_rapier:['steel',.021,0],last_processional:['steel',.052,0]
};

function sword(w,id,x,y,g){
  const [metal,width,bend]=swords[id],neck=Math.min(.156,g);
  w.blade([[0,neck,.021],[0,neck+.047,width*.85],[bend*.26,y*.53,width],
    [x*.58+bend*.18,y*.77,width*.82],[x,y,.001]],metal,id==='vestry_shard'?'teal':'brass');
  if(id==='last_processional'){
    for(const s of [-1,1])w.blade([[s*.058,neck*.86,.017],[s*.065,neck+.066,.026],[s*.074,neck+.189,.001]],'bone');
  }
  if(id==='twilight_shear')w.blade([[-.014,neck,.014],[-.050,y*.48,.029],[-.030,y*.78,.001]],'teal');
  if(id==='sainted_sabre'||id==='hourhand_rapier'){
    const handle=w.p(-.02,-.08),ward=w.p(-.066,neck);
    w.rod(handle,w.p(-.10,.004),.010,.008);w.rod(w.p(-.10,.004),ward,.008,.012);
    if(id==='hourhand_rapier')w.hoop(w.p(0,.105),.067,.052,.009,'brass',[1.02,0,0]);
  }
  const joint=Object.keys(w.row.joints).find(n=>n!=='Grip');
  w.on(joint,p=>{
    if(id==='hourhand_rapier'){
      w.rod(p,add(p,[.052,.045,.012]),.007,.003,'brass',5);
      w.ell(p,[.020,.016,.018],'glass');
    }else{
      w.ell(p,[.026,.019,.024],id==='pallid_moon'?'teal':'ember');
      w.hoop(p,.031,.027,.006,'brass',[.35,0,0]);
    }
  });
}

function longWard(w,id,x,y){
  const collar=w.u(w.pivot('ProcessionPennon'))+.015,s=Math.sign(x);
  const grip=w.profile.supportGrip;
  w.rod(w.p(0,-.38),w.p(0,collar+.07),.019,.020,id==='bone_ladder'?'bone':'wood',9);
  w.wrap(add(grip,w.p(0,-.056)),add(grip,w.p(0,.056)));
  w.rod(w.p(0,collar-.048),w.p(0,collar+.045),.032,.031,'brass');
  w.rod(w.p(0,-.41),w.p(0,-.36),.006,.024,'brass');
  // Each tool's leading contact is an integral corner of its metal face.
  if(w.profile.family==='scythe'){
    const lift={requiem_crook:.20,merchant_scales:.104,mourning_oar:.15}[id];
    w.blade([[0,collar,.036],[x*.20,collar+lift*.80,.047],[x*.45,collar+lift,.052],
      [x*.77,collar+lift*.68,.040],[x*.93,(y+collar+lift*.34)/2,.024],[x,y,.001]],
      id==='mourning_oar'?'bone':'steel','brass');
    if(id==='merchant_scales'){
      for(const t of [.29,.69]){
        const c=w.p(x*t,collar-.06);w.rod(w.p(x*t,collar+.06),c,.004);
        w.ell(c,[.044,.013,.034],'brass');
      }
    }
  }else{
    w.plate([[0,collar-.092],[s*.085,collar-.04],[x,y],[x*.78,y+.09],
      [s*.09,y+.07],[s*.034,collar+.173],[-s*.032,collar+.07]],.018,'steel');
    w.blade([[0,collar,.025],[0,collar+.13,.030],[0,collar+.29,.001]],'bone');
    if(id==='bone_ladder'){
      for(let i=0;i<3;i++)w.rod(w.p(.03,collar-.04+i*.048),w.p(.18,collar-.04+i*.048),.014,.009,'bone');
    }else if(id==='sunken_abbot')w.hoop(w.p(-s*.099,collar+.056),.064,.078,.010,'brass');
  }
  w.on('ProcessionPennon',p=>{
    const q=add(p,[s*.077,-.075,.013]);
    w.panel([p,add(p,[s*.034,.032,.015]),q,add(q,[s*.036,-.12,.014]),
      add(q,[s*.006,-.085,.018]),add(q,[-s*.030,-.103,.010])],[0,0,.004],'cloth','hide');
  });
}

function handTools(w,id,x,y,g){
  const guard=w.profile.guardSegment,tip=w.profile.strikeFace.center;
  const p=(sx,u,d=0)=>w.p(sx,u,d);
  const rod=(a,b,r,t,mat)=>w.rod(p(...a),p(...b),r,t,mat);
  const moving=(name,fn)=>w.on(name,fn);
  switch(id){
    case 'vesper_tollfork':{
      const start=g*.97;
      for(const s of [-1,1]){
        const tx=s*Math.abs(x);
        w.blade([[s*.016,start,.014],[s*.071,start+.105,.017],[tx,start+.23,.014],[tx,y,.001]],'bone','brass',.007);
      }
      moving('IvoryClapper',q=>{const e=add(q,w.p(0,.16));w.rod(q,e,.007,.005);w.ell(e,[.022,.031,.018],'bone');});
      break;
    }
    case 'archivists_feather':{
      w.blade([[0,g,.012],[-.035,y*.5,.033],[x*.9,y*.78,.039],[x,y,.002]],'bone','brass');
      moving('QuillBarbs',q=>{for(let i=0;i<5;i++){
        const v=add(q,p(-i*.007,.026*i));
        w.rod(v,add(v,p(-.045,.062)),.008,.001,'bone',5);
      }});break;
    }
    case 'sextons_knocker':case 'rose_of_thorns':case 'shrine_crown':case 'fever_spur':{
      const rose=id==='rose_of_thorns',star=id==='fever_spur';
      const middle=y*.68;
      w.plate([[-.085,g*.65],[.083,g*.70],[.105,middle],[.064,y*.9],[-.060,y*.88],[-.108,middle]],
        .027,id==='sextons_knocker'?'bone':'iron','brass');
      w.rod(p(x,middle),tip,.026,.009,'bone');
      if(star){
        for(let i=0;i<7;i++){const a=2*Math.PI*i/7;
          rod([x*.6,middle],[x*.6+Math.cos(a)*.086,middle+Math.sin(a)*.081],.019,.002,'bone');}
      }else if(id==='shrine_crown'){
        for(let i=-2;i<=2;i++)rod([i*.035,middle],[i*.047,y-.018*Math.abs(i)],.012,.002,'brass');
      }
      for(const name of Object.keys(w.row.joints).filter(n=>n!=='Grip')){
        moving(name,q=>{
          if(rose){const i=Number(name.slice(-1)),a=i*Math.PI*2/5;
            w.rod(q,add(q,p(Math.cos(a)*.057,.068,Math.sin(a)*.042)),.023,.004,'cloth');}
          else w.ell(q,[.030,.022,.027],id==='shrine_crown'?'cloth':'teal');
        });
      }break;
    }
    case 'cloister_mill':{
      const c=w.pivot('SpokeDial');w.rod(p(0,.04),c,.022,.019,'brass');
      w.hoop(c,.171,.192,.017,'iron',[.17,0,0]);w.rod(c,tip,.015,.010,'brass');
      moving('SpokeDial',q=>{for(let i=0;i<8;i++){
        const a=i*Math.PI/4,e=add(q,[Math.cos(a)*.161,Math.sin(a)*.182,Math.sin(a)*.032]);
        w.rod(q,e,.012,.006,'brass',5);}
        w.ell(q,[.03,.03,.018],'ember');});break;
    }
    case 'hearse_lantern':case 'matins_clapper':{
      const lantern=id==='hearse_lantern',name=lantern?'LanternGlass':'SwingLink',c=w.pivot(name);
      w.rod([0,0,0],guard[0],.015,.012,'hide');
      w.rod(guard[1],c,.008,.006,'brass');
      w.rod(c,tip,.004,.004,'brass',5);
      moving(name,q=>{
        const bulb=mix(q,tip,.66);w.rod(q,bulb,.009,.006);
        w.ell(bulb,[.047,.061,.044],lantern?'glass':'iron');
        for(const s of [-1,1]){
          const mid=add(bulb,[s*.056,0,0]);
          w.rod(q,mid,.007,.006);w.rod(mid,tip,.007,.005);
        }
      });break;
    }
    case 'cistern_talon':case 'auricle_hook':{
      const claw=id==='cistern_talon',n=claw?3:1;
      for(let i=0;i<n;i++){
        const left=claw?(i-1)*.058:0;
        w.blade([[left,g,.016],[left,y*.55,.025],[left+x*.3,y*.77,.018],[left+x,y,.001]],'bone','iron');
      }
      const name=claw?'OuterClaw':'WristCuff';
      moving(name,q=>{if(claw){w.rod(q,add(q,p(.043,.132)),.018,.003,'bone');}
        else w.hoop(q,.072,.054,.009,'hide',[.62,0,0]);});break;
    }
    case 'court_seal':case 'salt_wedge':{
      const c=p(x*.45,y*.85);w.rod(p(0,.04),c,.022,.025,'hide');
      w.plate([[x-.065,y-.021],[x+.075,y-.022],[x+.097,y+.046],[x-.077,y+.056]],.044,'bone','brass');
      w.rod(c,tip,.027,.009,'brass');for(const name of Object.keys(w.row.joints).filter(n=>n!=='Grip')){
        moving(name,q=>{w.ell(q,[.038,.022,.030],'brass');w.rod(q,c,.010,.006,'hide');});
      }break;
    }
    case 'cadaver_loom':case 'iron_psalter':case 'empty_bier':{
      const loom=id==='cadaver_loom',book=id==='iron_psalter',center=mix(guard[0],guard[1],.5);
      const h=loom?.30:.29,half=loom?.125:book?.137:.158;
      const c=w.u(center);const d=center[1]*w.relief[1]+center[2]*w.relief[2];
      const points=[[-half*.62,c-h*.59,d],[-half,c-h*.31,d],[-half,c+h*.24,d],
        [-half*.72,c+h*.45,d],[half*.75,c+h*.45,d],[half,c+h*.26,d],[half,c-h*.34,d],[0,c-h*.63,d]];
      if(!loom)w.plate(points,.017,book?'velvet':'wood','brass');
      for(let i=0;i<points.length;i++)w.rod(p(...points[i]),p(...points[(i+1)%points.length]),.012,.010,'brass');
      w.rod([0,0,0],center,.021,.016,'hide');w.rod(center,tip,.014,.010,'iron');
      const name=Object.keys(w.row.joints).find(n=>n!=='Grip');
      moving(name,q=>{if(loom){for(const s of [-1,0,1]){
        w.rod(add(q,p(s*.045,-.080)),add(q,p(s*.047,.135)),.006,.005,'bone',5);}}
        else {w.ell(q,[.053,.044,.014],book?'ember':'cloth');}
      });break;
    }
    case 'monastic_fan':{
      const names=Object.keys(w.row.joints).filter(n=>n!=='Grip').sort((a,b)=>parseInt(a.slice(7))-parseInt(b.slice(7)));
      const radial=(q,a,r)=>add(q,p(Math.cos(a)*r,Math.sin(a)*r));
      names.forEach((n,i)=>moving(n,q=>{
        const a=(i*.155+.043)*Math.PI, r=.272;
        w.rod(q,radial(q,a,r),.010,.005,'bone',5);
        w.sheet([radial(q,a,.075),radial(q,a,r),radial(q,a+.32,r*.974),radial(q,a+.32,.075)],i%2?'cloth':'teal');
      }));
      w.rod(p(-.028,g),tip,.010,.005,'brass');break;
    }
    case 'oubliette_key':{
      rod([0,g],[0,y],.021,.018,'brass');
      w.plate([[0,y-.152],[.098,y-.152],[.098,y-.117],[.054,y-.117],[.054,y-.07],
        [.091,y-.07],[.091,y-.023],[0,y-.023]],.017,'iron');
      w.hoop(p(0,-.07),.060,.045,.009);
      moving('SlidingWard',q=>w.ell(q,[.027,.029,.014],'iron'));
      break;
    }
    case 'choir_rattle':{
      const a=p(0,g*.79),mid=mix(a,tip,.54);
      w.rod(p(0,.045),a,.022,.018,'hide');
      for(let i=0;i<6;i++){const angle=i*Math.PI/3;
        const e=add(mid,p(Math.cos(angle)*.10,0,Math.sin(angle)*.064));
        w.rod(a,e,.011,.009);w.rod(e,tip,.009,.008);}
      moving('RattleBeads',q=>{for(const s of [-1,0,1]){
        const m=add(mid,p(s*.031,s*.017));w.rod(q,m,.007,.004);w.ell(m,[.019,.022,.017],'bone');}});
      break;
    }
    case 'widow_braid':{
      let prev=p(0,.1);
      for(const name of Object.keys(w.row.joints).filter(n=>n.startsWith('Braid'))){
        const q=w.pivot(name);w.rod(prev,q,.012,.010,'hide');
        moving(name,m=>{w.ell(m,[.018,.017,.02],'brass');w.rod(m,add(m,p(.023,.046)),.009,.002,'bone');});
        prev=q;
      }w.rod(prev,tip,.012,.002,'iron');break;
    }
    case 'embalmer_comb':{
      const names=Object.keys(w.row.joints).filter(n=>n!=='Grip');
      w.rod(w.pivot(names[0]),w.pivot(names.at(-1)),.018,.017,'brass');
      w.rod([0,0,0],w.pivot(names[0]),.017,.014,'hide');
      names.forEach((n,i)=>moving(n,q=>{w.rod(q,add(q,[.080,.043+i*.008,-.019]),.011,.002,'bone');}));
      w.rod(w.pivot(names.at(-1)),tip,.009,.003,'bone');break;
    }
    default:throw Error('Missing melee silhouette '+id);
  }
}

export function sculptMelee(w){
  const id=w.row.id,profile=w.profile,tip=profile.strikeFace.center;
  const g=profile.guardSegment;
  const guard=w.u(mix(g[0],g[1],.5));
  const start=Math.max(.06,Math.min(.122,Math.abs(guard)));
  w.wrap(w.p(0,-.086),w.p(0,start));
  // This fixed rail carries the defensive contact through all accent clips.
  w.rod(g[0],g[1],profile.supportGrip?.011:.013,.011,'brass',8);
  if(profile.supportGrip)longWard(w,id,tip[0],w.u(tip));
  else if(swords[id])sword(w,id,tip[0],w.u(tip),Math.abs(guard));
  else handTools(w,id,tip[0],w.u(tip),guard);
}
