import { add, mix } from './weapon_form.mjs';

// Each chapel workshop has a distinct outline and finish. Decorative workings
// live below or beside the open sight channel used for rhythm interceptions.
const pistols={
 eclipse_monocle:['iron','glass'],trinity_flame:['wax','cloth'],vesper_bellows:['hide','cloth'],
 tide_conch:['bone','teal'],baroness_glass:['glass','brass'],sigil_fingers:['bone','steel'],
 rite_chalice:['brass','ember'],borrowed_minute:['iron','brass'],
 pilgrims_compass:['brass','glass'],condemned_visage:['ceramic','hide'],
};
const rifles={
 dolmen_oracle:['wood','teal'],abbey_positive:['wood','velvet'],chimes_of_ice:['glass','iron'],
 comet_brood:['iron','ember'],witness_spindle:['brass','teal'],triune_obelisk:['bone','iron'],
 rook_of_frost:['glass','bone'],ossicle_hive:['bone','cloth'],fog_horn:['brass','hide'],
};
// Span, rearward sweep, wingtip height, membrane chord and edge material.
const bows={
 votive_moth:[.29,.135,.027,.135,'wax','glass'],rag_herald:[.35,.115,.077,.075,'cloth','hide'],
 star_almanac:[.28,.182,.034,.082,'parchment','brass'],writ_of_storms:[.39,.103,.044,.066,'glass','iron'],
 choir_diadem:[.24,.13,.092,.100,'cloth','brass'],hypnotists_plumb:[.30,.143,-.077,.061,'iron','brass'],
 pilgrims_shell:[.23,.15,.035,.131,'ceramic','bone'],heart_of_rain:[.40,.167,.024,.047,'teal','brass'],
 shrouded_wheel:[.26,.11,.013,.081,'hide','iron'],signal_vesper:[.36,.081,.051,.089,'velvet','iron'],
};

function aperture(w,center,r,material){
  w.hoop(center,r,r,.0065,material);
  const under=add(center,[0,-r,0]);w.rod(under,add(under,[0,-.038,0]),.012,.009,'brass',6);
}

function pistol(w,id,l,h){
  const [base,accent]=pistols[id];
  const frame=(width,points,mat)=>w.panel(points.map(([z,y])=>[-width/2,y,z]),[width,0,0],mat);
  w.wrap([0,-.090,.047],[0,.037,-.009]);
  frame(.047,[[.045,.025],[.050,.08],[.018,.112],[-.01,.112],[-.01,.055],[.019,.022]],base);
  frame(.043,[[-.012,.052],[-.020,.031],[-.076,.044],[-.080,.080],[-.052,.085],[-.047,.054]],'brass');
  w.sleeve([0,.070,-.053],[0,.077,-l],[[0,.025,.019],[.21,.032,.021],[.76,.020,.018],[1,.025,.021]],base);
  // The single ornamented cylinder leaves the rear grip bolts exposed.
  w.on('Cylinder',p=>{
    w.rod(add(p,[0,0,.019]),add(p,[0,0,-.019]),.025,.026,'iron',12);
    for(let i=0;i<6;i++){
      const a=i*Math.PI/3,offset=[Math.cos(a)*.017,Math.sin(a)*.017,0];
      const c=add(p,offset);w.rod(add(c,[0,0,.021]),add(c,[0,0,.017]),.006,.006,'brass',6);
    }
  });
  switch(id){
    case 'eclipse_monocle':w.on('EclipseLens',p=>{
      w.hoop(p,.048,.048,.008,'brass');w.ell(p,[.036,.035,.008],'glass');
      w.rod(add(p,[.035,-.027,0]),add(p,[.054,-.042,.013]),.009,.008);
    });break;
    case 'trinity_flame':w.on('TaperCluster',p=>{
      for(let i=-1;i<=1;i++){
        const end=[i*.038,.090,-l*(1-.11*Math.abs(i))];
        w.rod(add(p,[i*.009,0,0]),end,.019,.012,'wax');
        w.rod(end,add(end,[0,.01,-.031]),.012,.001,'ember',5);
      }
    });break;
    case 'vesper_bellows':{
      for(let i=0;i<5;i++)w.on('Pleat'+i,p=>{
        const r=.047-i*.004; w.sleeve(add(p,[0,-.002,.013]),add(p,[0,-.002,-.013]),
          [[0,r*.67,.019],[.48,r,.032],[1,r*.68,.020]],i%2?'hide':'cloth',8);
      });
      w.on('BellowsLip',p=>w.sleeve(p,[0,.087,-l],[[0,.032,.018],[.66,.026,.019],[1,.038,.024]],'brass'));
      break;
    }
    case 'tide_conch':w.on('ShellWhorl',p=>{
      for(let i=0;i<4;i++){
        const c=add(p,[-.008*i,-.005,-.031*i]);
        w.ell(c,[.052-.007*i,.043-.004*i,.058-.006*i],i%2?'wax':'bone',[0,.32,-.24]);
      }
    });break;
    case 'baroness_glass':w.on('GlassReed',p=>{
      w.sleeve(p,[0,.078,-l+.009],[[0,.019,.017],[.47,.014,.014],[.91,.013,.011],[1,.008,.012]],'glass',6);
      for(const s of [-1,1])w.rod(add(p,[s*.024,-.014,0]),[s*.014,.061,-l*.81],.009,.004,'brass',6);
    });break;
    case 'sigil_fingers':w.on('SigilFingers',p=>{
      for(let i=0;i<4;i++){
        const x=(i-1.5)*.024,z=-l+.024*Math.abs(i-1);
        const knuckle=[x,.090,-l*.65];
        w.rod(add(p,[x*.52,0,0]),knuckle,.017,.013,'bone');
        w.ell(knuckle,[.016,.016,.015],'brass');
        w.rod(knuckle,[x*.92,.072,z],.013,.003,'bone');
      }
    });break;
    case 'rite_chalice':w.on('ChaliceCup',p=>{
      w.sleeve(p,[0,.085,-l],[[0,.027,.023],[.31,.012,.013],[.48,.019,.017],
        [.87,.058,.046],[1,.066,.049]],'brass',10);
      for(const s of [-1,1])w.hoop([s*.043,.086,-l*.70],.039,.041,.005,'brass',[0,1.3,0]);
    });break;
    case 'borrowed_minute':w.on('ClockHands',p=>{
      for(const s of [-1,1]){
        const c=add(p,[s*.040,-.002,-.052]);
        w.ell(c,[.009,.040,.040],'wax');
        w.hoop(c,.044,.044,.006,'brass',[0,Math.PI/2,0]);
        w.rod(add(c,[s*.01,0,0]),add(c,[s*.01,.025,-.019]),.004,.002,'iron',5);
      }
    });break;
    case 'pilgrims_compass':w.on('CompassFork',p=>{
      for(const s of [-1,1]){
        const e=[s*.048,.090,-l*.61];
        w.rod(p,e,.014,.011,'brass');
        w.rod(e,[s*.011,.085,-l],.011,.005,'brass');
      }
      w.ell(add(p,[0,0,-.062]),[.023,.016,.042],'glass');
    });break;
    case 'condemned_visage':w.on('PorcelainMask',p=>{
      for(const s of [-1,1]){
        const c=add(p,[s*.032,-.004,-.018]);
        w.ell(c,[.016,.028,.047],'ceramic',[.061,0,0]);
        w.ell(add(c,[s*.015,.008,-.017]),[.004,.008,.011],'iron');
        w.rod(add(c,[s*.001,-.011,-.022]),add(c,[s*.008,-.029,-.048]),.017,.002,'bone',5);
      }
    });break;
  }
  aperture(w,w.profile.interceptDisk.center,Math.min(.061,w.profile.interceptDisk.radius),accent==='cloth'?'brass':accent);
  aperture(w,[0,h,-l],.022,'brass');
}

function stock(w,l,support,mat,open){
  w.wrap([0,-.09,.046],[0,.035,-.018]);
  const butt=Math.min(.322,.20+l*.13);
  if(open){
    for(const s of [-1,1])for(const y of [-.036,.056]){
      const a=[s*.012,.035,0],m=[s*.037,y,butt*.64],e=[s*.026,y-.020,butt];
      w.rod(a,m,.014,.012,mat);w.rod(m,e,.013,.016,mat);
    }
    w.rod([0,-.06,butt],[0,.041,butt],.028,.024,'brass');
  }else{
    w.panel([[-.017,.036,-.025],[-.017,.074,.036],[-.017,.069,butt*.60],
      [-.017,.078,butt*.95],[-.017,.040,butt],[-.017,-.065,butt],[-.017,-.046,butt*.75],
      [-.017,.005,butt*.38]], [.035,0,0],mat);
  }
  w.wrap(add(support,[0,0,.057]),add(support,[0,0,-.057]));
  w.rod([0,.063,.023],[0,.065,-l],.021,.016,'iron',8);
  w.sleeve([0,.065,-.070],[0,.059,-l*.68],[[0,.032,.027],[.20,.038,.029],
    [.76,.033,.020],[1,.026,.020]],mat,8);
  for(const s of [-1,1])w.ell([s*.022,.034,butt*.83],[.007,.012,.013],'brass');
}

function lever(w){
  if(!w.row.joints.Lever)return;
  w.on('Lever',p=>{
    const path=[p,add(p,[0,-.037,-.038]),add(p,[0,-.094,-.012]),
      add(p,[0,-.121,.038]),add(p,[0,-.104,.061]),add(p,[0,-.031,.033])];
    for(let i=1;i<path.length;i++)w.rod(path[i-1],path[i],.008,.007,'brass',6);
  });
}

function rifle(w,id,l,h){
  const [body,accent]=rifles[id],support=w.profile.supportGrip;
  stock(w,l,support,body,['dolmen_oracle','witness_spindle','triune_obelisk','fog_horn'].includes(id));
  lever(w);
  const profile=w.profile;
  if(profile.loadWindow){
    for(const s of [-1,1]){
      const [x,y,z]=profile.loadWindow;
      w.rod([s*x,y,z+.063],[s*x,y,z-.062],.007,.007,'brass',6);
      w.ell([s*x,profile.glyphMount[1],profile.glyphMount[2]],[.006,.013,.014],accent);
    }
  }
  switch(id){
    case 'dolmen_oracle':case 'chimes_of_ice':case 'comet_brood':case 'triune_obelisk':{
      const name=Object.keys(w.row.joints).find(n=>n!=='Lever'&&n!=='Grip');
      w.on(name,q=>{
        w.rod(add(q,[0,0,.016]),add(q,[0,0,-.019]),.028,.022,'brass');
      });
      for(let i=0;i<(id==='comet_brood'?3:4);i++)for(const s of [-1,1]){
        const c=[s*.034,.078,-l*(.36+i*.12)];
        if(id==='chimes_of_ice'){
          w.rod(c,add(c,[s*.019,-.076+.014*(i%3),-.029]),.014,.002,'glass',5);
        }else if(id==='comet_brood'){
          w.ell(c,[.033-.002*i,.029,.042],i%2?'ember':'bone');
          w.rod(add(c,[s*.015,0,-.017]),add(c,[s*.025,0,-.073]),.009,.001,'brass',5);
        }else if(id==='triune_obelisk'){
          w.rod(c,add(c,[s*.017,.034,-.06]),.021,.002,i%2?'bone':'iron',4);
        }else{
          const p=add(c,[s*.020,.035,-.006]);
          w.panel([c,add(c,[0,-.017,-.058]),add(p,[0,0,-.051]),p],[s*.008,.004,0],'bone');
        }
      }break;
    }
    case 'abbey_positive':w.on('OrganRank',p=>{
      for(let i=-2;i<=2;i++){
        const c=add(p,[i*.024,0,0]),e=[i*.024,.088,-l*(1-.108*Math.abs(i))];
        w.rod(c,e,.016,.014,'brass');
        w.rod(add(e,[0,0,.020]),e,.020,.018,'bone',8);
      }
    });break;
    case 'witness_spindle':w.on('WitnessCage',p=>{
      for(const s of [-1,1]){
        const mid=[s*.063,.085,-l*.49],end=[s*.011,.077,-l*.88];
        w.rod(p,mid,.012,.009,'brass');w.rod(mid,end,.009,.006,'brass');
      }
      w.ell([0,.079,-l*.48],[.019,.022,.114],'glass');
    });break;
    case 'rook_of_frost':w.on('RookTurret',p=>{
      w.sleeve(p,[0,.082,-l],[[0,.042,.042],[.30,.051,.044],[.73,.030,.029],[1,.041,.036]],'glass',6);
      for(const s of [-1,1])for(let i=0;i<4;i++){
        const c=[s*.030,.110,-l*(.32+i*.16)];w.rod(c,add(c,[s*.008,.026,0]),.013,.011,'bone',4);
      }
    });break;
    case 'ossicle_hive':w.on('OssicleRibs',p=>{
      for(let i=0;i<5;i++)for(const s of [-1,1]){
        const off=-i*.066,a=add(p,[0,.012,off]),b=add(p,[s*.051,-.012,off-.021]);
        w.rod(a,b,.014,.011,'bone');w.rod(b,add(p,[s*.018,-.040,off-.041]),.011,.006,'bone');
      }
    });break;
    case 'fog_horn':{
      w.on('HornSlide',p=>w.sleeve(p,[0,.073,-l*.85],[[0,.019,.017],[.70,.029,.021],[1,.041,.034]],'brass'));
      w.on('HornBell',p=>w.sleeve(p,[0,.072,-l],[[0,.034,.027],[.72,.054,.045],[1,.078,.057]],'brass'));
      break;
    }
  }
  aperture(w,profile.interceptDisk.center,Math.min(.063,profile.interceptDisk.radius),'brass');
  aperture(w,[0,h,-l],.021,'brass');
}

function bow(w,id,l,h){
  const [span,sweep,lift,chord,membrane,edge]=bows[id];
  stock(w,l,w.profile.supportGrip,edge,['rag_herald','star_almanac','hypnotists_plumb','signal_vesper'].includes(id));
  const ends=[];
  for(const s of [-1,1]){
    const name=s<0?'Wing.L':'Wing.R';
    w.on(name,base=>{
      const y=base[1],z=base[2];
      const joints=[base,[s*span*.44,y+lift*.42,z+.01],
        [s*span*.75,y+lift+(id==='writ_of_storms'?-.081:0),z+sweep*.35],
        [s*span,y+lift*.65,z+sweep]];
      for(let i=1;i<joints.length;i++){
        const a=joints[i-1],b=joints[i],d=chord*(i===1?.67:i===2?1:.4);
        const rib=add(mix(a,b,.66),[0,-.013,d]);
        w.sheet([a,b,rib],membrane);w.rod(a,b,.015-i*.002,.012-i*.002,edge);
        w.rod(a,rib,.008,.005,'brass',5);w.rod(rib,b,.006,.004,'brass',5);
      }
      const end=joints.at(-1);
      ends.push(end);
      if(id==='choir_diadem'||id==='star_almanac'){
        const crest=joints[2];w.rod(crest,add(crest,[s*.012,.07,0]),.015,.001,'brass',5);
      }
      if(id==='votive_moth'||id==='pilgrims_shell'||id==='heart_of_rain'){
        const spot=mix(joints[1],joints[2],.52);
        w.ell(add(spot,[0,-.007,chord*.3]),[.033,.008,.036],'teal');
      }
      if(id==='hypnotists_plumb'){
        w.rod(end,add(end,[0,-.064,0]),.005,.004);w.ell(add(end,[0,-.073,0]),[.018,.027,.018],'brass');
      }
    });
  }
  w.on('StringNotch',p=>{
    for(const e of ends)w.rod(p,e,.003,.0025,'bone',5);
    w.ell(p,[.018,.011,.025],'iron');
  });
  aperture(w,w.profile.interceptDisk.center,Math.min(.059,w.profile.interceptDisk.radius),'brass');
  aperture(w,[0,h,-l],.019,'brass');
}

function relic(w,id,l,h){
  const center=w.profile.interceptDisk.center;
  w.wrap([0,-.091,.016],[0,.093,0]);
  for(const s of [-1,1]){
    const mid=[s*.078,h*.59,center[2]*.64];
    const rim=add(center,[s*.094,-.05,0]);
    w.rod([s*.015,.077,.002],mid,.019,.012,'bone');w.rod(mid,rim,.012,.009,'brass');
    w.rod(rim,[s*.053,h-.064,-l],.010,.005,'brass',6);
  }
  if(id==='mortuary_orrery'){
    w.on('PlanetaryOrbit',p=>{
      for(const [r,angle] of [[.096,.19],[.118,-.65]])w.hoop(p,r,r,.008,'brass',[.57,angle,0]);
      for(const s of [-1,1])w.ell(add(p,[s*.113,-.021,.016]),[.021,.020,.021],s>0?'glass':'bone');
    });
  }else if(id==='rose_window'){
    w.on('RoseTracery',p=>{
      for(let i=0;i<7;i++){
        const a=i*Math.PI*2/7,c=add(p,[Math.cos(a)*.081,Math.sin(a)*.081,0]);
        w.hoop(c,.029,.035,.005,i%2?'brass':'teal',[0,0,a]);
      }
    });
  }else{
    for(const [name,s] of [['CenserL',-1],['CenserR',1]])w.on(name,p=>{
      const bowl=add(p,[s*.080,-.055,-.089]);
      w.rod(p,add(bowl,[s*.029,.011,0]),.005,.004,'brass',5);
      w.rod(p,add(bowl,[-s*.029,.011,0]),.005,.004,'brass',5);
      w.ell(bowl,[.042,.033,.043],'brass');w.ell(add(bowl,[0,.018,0]),[.025,.021,.025],'ember');
    });
  }
  aperture(w,center,.068,'brass');aperture(w,[0,h,-l],.045,'brass');
}

export function sculptRanged(w){
  const {id,profile}=w.row;
  const [,,z]=profile.returnSocket.center,h=profile.returnSocket.center[1],l=-z;
  if(pistols[id])pistol(w,id,l,h);
  else if(rifles[id])rifle(w,id,l,h);
  else if(bows[id])bow(w,id,l,h);
  else relic(w,id,l,h);
}
