// The silhouettes follow the 32 ward briefs in review/denizen-variety.md.
// The higher-detail ward treatment pairs ribbed brass with exposed tissue,
// dark vestments, split face plates and a warm opening at the active part.
import {Figure, sides, sideName} from './denizen_form.mjs';
import {oddBodies} from './denizen_odd.mjs';

// Real scale, hip height, shoulder height, width, thickness, forward lean,
// outer garment, face surface and lower body. Body coordinates precede scale.
const people = {
  ink_surgeon: [.87,.85,1.43,.245,.14,.15,'cloth','wax','split'],
  flue_keeper: [1.04,.94,1.46,.21,.135,.17,'cloth','iron','split'],
  cistern_diver: [.80,.68,1.25,.35,.23,.06,'iron','brass','boots'],
  mortuary_bellows: [.92,.73,1.30,.34,.23,.21,'hide','iron','boots'],
  glass_lecturer: [1.15,1.02,1.56,.20,.12,.01,'teal','glass','stilt'],
  vestry_porter: [1.02,.73,1.34,.31,.20,.23,'hide','bone','split'],
  choir_twin: [.89,.79,1.38,.30,.16,.11,'cloth','wax','robe'],
  vesper_astronomer: [1.12,1.01,1.57,.20,.14,.02,'cloth','brass','stilt'],
  night_cartographer: [.79,.88,1.40,.215,.13,.20,'teal','bone','split'],
  tithe_weight: [1.06,.70,1.34,.37,.22,.02,'iron','bone','boots'],
  latch_bailiff: [1.03,.85,1.48,.32,.18,.02,'iron','iron','boots'],
  wheel_penitent: [.87,.72,1.24,.23,.13,.20,'hide','bone','wheel'],
  urn_groom: [.69,.67,1.21,.29,.18,.07,'teal','glass','robe'],
  wax_arbitrator: [.91,.72,1.36,.32,.16,.015,'cloth','wax','robe'],
  quay_knocker: [.88,.70,1.22,.36,.21,.20,'iron','iron','boots'],
  undertow_usher: [1.08,.83,1.39,.24,.15,.03,'teal','teal','robe'],
  velum_dancer: [1.06,1.04,1.55,.19,.12,.03,'cloth','wax','split'],
  knuckle_pilgrim: [.83,.61,1.14,.36,.20,.29,'hide','bone','knuckle'],
  mirrorgraft: [1.03,.98,1.50,.26,.14,.05,'iron','glass','stilt'],
  scarlet_almoner: [.84,.80,1.39,.27,.18,.09,'cloth','wax','robe'],
  ossuary_surrogate: [1.13,.95,1.44,.21,.12,.03,'bone','bone','stilt'],
};

function human(f,id,[,hip,shoulder,w,d,lean,coat,face,legs]){
  const body=f.joint('Pelvis','root',[0,hip,0],'body');
  const chest=body.joint('Sternum',[0,.14,0],'body');
  const h=shoulder-hip-.14;
  if(id==='ossuary_surrogate'){
    chest.rod('skin',[0,-.10,0],[0,h,lean],.028,.040);
    chest.rod('brass',[-w,h,lean],[w,h,lean],.034,.030);
    chest.ell('ember',[0,.04,.04],[.051,.072,.04]);
  }else{
    chest.loft(coat,[[-.18,w*.78,d*.93,-.01],[.015,w*.56,d*.8],
      [h*.66,w*.98,d*1.07,lean*.64],[h,w*1.06,d*.87,lean],[h+.03,w*.66,d*.69,lean]],10);
  }
  // Long quartered skirts fall away from the attacking wrist. Each gore
  // has a convex ridge, an irregular hem, lining and a narrow metal braid.
  const bare=['ossuary_surrogate','wheel_penitent','knuckle_pilgrim','mortuary_bellows','tithe_weight','quay_knocker'];
  if(!bare.includes(id)){
    const length=legs==='robe'?hip*.93:hip*.77;
    for(let i=0;i<7;i++){
      const mid=(i-3)*.88;
      const point=(a,r,depth,y,z=0)=>[r*Math.sin(a),y,z+depth*Math.cos(a)];
      const upper=a=>point(a,w*.63,d*.9,.025);
      const lower=(a,y)=>point(a,w*1.05,d*1.47,y,-.095);
      const low=-length*(.86+.12*Math.cos(mid+1.1));
      const curve=(a)=>point(a,w*.89,d*1.17,-length*.53,-.032);
      const left=mid-.36,right=mid+.36;
      const material=i%3===0?'bone':'cloth';
      const hemA=lower(left,low+.041);
      const hemB=lower(right,low+.075*(1+i%2));
      const tip=lower(mid,low-.075*(i%2));
      body.sheet(material,[upper(left),curve(left),curve(mid),upper(mid)]);
      body.sheet(material,[upper(mid),curve(mid),curve(right),upper(right)]);
      body.sheet(material,[curve(left),hemA,tip,curve(mid)]);
      body.sheet(material,[curve(mid),tip,hemB,curve(right)]);
      if(i%2===0)body.rod('brass',curve(left),hemA,.007,.005,4);
    }
  }
  // Split shoulder mantle sits over the arm inserts.
  for(const s of sides){
    chest.sheet(coat,[[s*w*.30,h+.045,lean+.07],[s*w,h+.015,lean+.08],
      [s*w*1.22,h-.11,lean+.02],[s*w*.82,h-.17,lean+d*.83]]);
    chest.rod('brass',[s*w*.28,h-.015,lean+d*.62],
      [s*w*.65,h-.11,lean+d*.81],.014,.01,5);
  }
  if(legs==='robe' || legs==='split'){
    const bottom=legs==='robe'?.10:hip*.42;
    body.loft(coat,[[bottom-hip,w*1.02,d*1.38,-.04],[-.07,w*.79,d*.97],[.10,w*.55,d*.78]],11);
    for(const s of sides){
      body.sheet('hide',[[s*w*.18,.03,d*.93],[s*w*.54,-.04,d*.94],
        [s*w*.64,bottom-hip-.065,d*1.11],[s*w*.21,bottom-hip+.055,d*1.32]]);
    }
  }
  const head=chest.joint('Mask',[0,h+.14,lean+.035],'head');
  const arms=[];
  const massive=['knuckle_pilgrim','quay_knocker','tithe_weight','mortuary_bellows'].includes(id);
  for(const s of sides){
    const side=sideName(s);
    if(legs!=='wheel'){
      const x=s*w*.56;
      const thigh=body.joint('Thigh'+side,[x,-.025,0],'leg'+side);
      const knee=[s*.056,-hip*.48,s*.046+.055];
      thigh.rod(legs==='stilt'?'bone':'hide',[0,0,0],knee,legs==='boots'?.121:.077,.055);
      const shin=thigh.joint('Shin'+side,knee,'leg'+side);
      shin.ell('brass',[0,-.01,.028],[.054,.057,.047]);
      const ankle=[s*.025,-hip*.52+.09,-.095];
      shin.rod(legs==='boots'?'iron':'bone',[0,0,0],ankle,legs==='boots'?.096:.048,.038);
      shin.ell('hide',[ankle[0],ankle[1]-.025,ankle[2]+.056],[.065,.04,.13]);
      if(legs==='stilt') shin.rod('brass',[0,0,.018],ankle,.040,.023);
      if(legs==='boots') shin.ell('iron',[0,-.045,.043],[.085,.125,.057]);
    }
    const upper=chest.joint('Arm'+side,[s*w,h-.035,lean],'arm'+side);
    const reach=legs==='knuckle'?.51:.29;
    const elbow=[s*.13,-reach,-.055];
    upper.rod('skin',[0,.016,0],elbow,massive?.124:.075,massive?.078:.045);
    const pauldron=upper.sub([s*.026,-.048,.012]);
    pauldron.loft(massive?'bone':coat,[[-.093,.104,.095],[-.055,massive?.149:.116,.109],
      [.02,massive?.148:.108,.105],[.081,.061,.068]],8);
    if(massive)upper.ell('bone',[s*.087,-.14,.036],[.079,.114,.077],[0,0,-s*.33]);
    const fore=upper.joint('Elbow'+side,elbow,'arm'+side);
    const wrist=[s*.055,legs==='knuckle'?-.43:-.15,.23];
    fore.rod('bone',[0,0,0],wrist,massive?.085:.051,massive?.065:.045);
    fore.ell('brass',[0,0,0],[.051,.049,.046]);
    if(massive)fore.ell('iron',[s*.03,wrist[1]*.58,wrist[2]*.58],
      [.096,.113,.13],[-.66,0,0]);
    fore.rod('brass',[0,-.02,.012],[s*.034,wrist[1]*.67,wrist[2]*.67],.058,.05,8);
    const palm=fore.joint('Hand'+side,wrist,s>0?'weapon':'armL');
    palm.ell('hide',[0,-.01,.018],[.063,.065,.052]);
    for(let i=0;i<3;++i){
      const x=(i-1)*.034;
      palm.rod('bone',[x,-.034,.034],[x+s*.007,-.091,.079],.015,.012,5);
      palm.rod('bone',[x+s*.007,-.091,.079],[x+s*.01,-.104,.099],.012,.005,5);
    }
    arms.push(palm);
  }
  if(legs==='wheel'){
    const wheel=body.joint('Axle',[0,-hip*.55,-.032],'legL');
    const r=hip*.45;
    wheel.ring('iron',[0,0,0],r,r,.034,[0,Math.PI/2,0]);
    for(let i=0;i<6;++i){
      const a=i*Math.PI/3;
      wheel.rod('bone',[0,0,0],[0,Math.sin(a)*r,Math.cos(a)*r],.019,.014);
    }
    body.rod('brass',[0,-.01,0],[0,-hip*.55,-.032],.085,.063);
  }
  return {body,chest,head,l:arms[0],r:arms[1],face,h,w,d,lean};
}

function mask(head,mat,shape='hood'){
  head.loft(mat,[[-.128,.058,.075,.01],[-.055,.112,.11,.013],
    [.073,.137,.112],[.154,.101,.087,-.013],[.19,.030,.051,-.034]],9);
  for(const s of sides){
    head.rod('iron',[s*.018,.052,.11],[s*.096,.077,.085],.022,.015);
    head.ell('ember',[s*.062,.047,.108],[.022,.012,.009]);
  }
  if(shape==='beak'){
    head.rod('bone',[0,.030,.086],[0,-.018,.218],.072,.040,7);
    head.rod('bone',[0,-.018,.218],[0,-.118,.302],.040,.002,7);
    for(const s of sides)head.ring('brass',[s*.077,.062,.091],.045,.041,.010,[0,s*.50,0]);
  }
  if(shape==='hood') head.sheet('cloth',[[-.12,.098,.064],[0,.195,.077],
    [.128,.102,.063],[.135,-.108,-.046],[0,-.18,-.115],[-.14,-.10,-.045]]);
}

function halo(s,r=.24){s.ring('brass',[0,.045,-.075],r,r,.015);}
function hook(s,x,y,z){
  s.rod('bone',[0,0,0],[x,y,z],.034,.017);
  s.rod('brass',[x,y,z],[x*.88,y-.065,z+.04],.022,.003);
}
function bars(s,points,mat,r=.025){
  for(let i=1;i<points.length;++i) s.rod(mat,points[i-1],points[i],r,r*.86);
}
function bill(s,dx,dy,dz){
  s.plate('iron',[[0,0],[dx*.4,dy*.60],[dx,dy],[dx*.71,dy*.57],[dx*.36,dy*.29]],dz,.025);
}
function quill(s){
  s.rod('brass',[0,-.10,.07],[.16,.51,.07],.018,.008);
  s.plate('bone',[[.04,.075],[.03,.36],[.17,.55],[.18,.37],[.22,.43],[.16,.25]],.07,.02);
}
function exoArm(chest,sign,h,w,lean){
  const side=sideName(sign);
  const base=chest.joint('Auxiliary'+side,[sign*w*.8,h*.35,lean*.5],'arm'+side);
  const bend=[sign*.17,-.10,.025], tip=[sign*.31,.025,.17];
  base.rod('bone',[0,0,0],bend,.043,.031);
  base.rod('iron',bend,tip,.034,.022);
  return base.sub(tip);
}

const regalia={
  ink_surgeon({head,l,r,chest,h,w,lean}){
    mask(head,'bone','beak');
    head.ring('brass',[-.121,-.026,.12],.052,.035,.012);
    for(const s of sides) {
      head.ring('brass',[s*.085,.065,.096],.041,.038,.012,[0,s*.29,0]);
      head.sheet('cloth',[[s*.044,.135,-.069],[s*.105,.118,-.058],
        [s*.166,-.025,-.195],[s*.188,-.16,-.249],[s*.104,-.066,-.196]]);
      const finger=exoArm(chest,s,h,w,lean);
      hook(finger,s*.065,.13,.1);
    }
    for(const [hand,sign] of [[l,-1],[r,1]]){
      const pivot=hand.sub([sign*.028,-.154,.055]);
      for(const s of sides){
        pivot.ring('brass',[s*.041,.091,0],.030,.065,.012,[0,0,s*.24]);
        pivot.plate('iron',[[0,.019],[s*.031,-.044],[s*.11,-.334],
          [s*.065,-.236],[s*.018,-.12]],.014*s,.018);
      }
      pivot.ell('brass',[0,0,.018],[.031,.029,.022]);
    }
    chest.ell('ember',[0,h*.59,.204],[.045,.070,.023]);
    chest.sub([0,h*.59-.06,.224]).arch(.095,.128,.008);
    const caseSocket=chest.sub([-.19,-.055,.09]);
    caseSocket.loft('teal',[[-.18,.087,.062],[-.12,.103,.076],[.085,.091,.07],[.14,.057,.055]],8);
    caseSocket.ring('brass',[0,.16,0],.048,.043,.012);
  },
  flue_keeper({head,chest,l,r,h,lean}){
    mask(head,'iron','beak');
    for(const s of sides){
      const vent=chest.sub([s*.135,h-.08,lean-.10]);
      vent.loft('iron',[[0,.072,.065],[.22,.051,.052,-.04],[.48+s*.053,.061,.061,-.08]],8);
      vent.ring('brass',[0,.48+s*.053,-.08],.06,.06,.013,[Math.PI/2,0,0]);
    }
    bars(r,[[0,-.22,0],[0,.65,0],[.13,.71,0],[.20,.66,0],[.20,.55,0]],'brass');
    const lamp=r.joint('LanternLight',[.2,.39,0],'fixed');
    lamp.ell('ember',[0,0,0],[.07,.13,.07]);lamp.ring('iron',[0,0,0],.09,.14,.015);
    l.bell('iron',[0,-.18,0],.105,.2);
  },
  cistern_diver({head,l,r}){
    head.ell('brass',[0,.025,0],[.23,.225,.19]);
    head.lens([0,.036,.174],.11,'iron');
    for(const s of sides){
      head.ring('bone',[s*.18,.012,.06],.072,.113,.021,[0,s*.76,0]);
      for(let i=0;i<3;++i) head.rod('brass',[s*(.095+i*.021),-.043,.17],
        [s*(.129+i*.022),.105,.164],.011);
    }
    r.rod('brass',[0,0,-.10],[0,.07,.40],.09,.11);
    const muzzle=r.joint('BrassNozzle',[0,.07,.40],'fixed');
    muzzle.ring('iron',[0,0,0],.10,.10,.015);
    muzzle.ell('teal',[0,0,-.001],[.089,.089,.009]);
    l.ell('iron',[0,-.04,0],[.105,.14,.12]);
  },
  mortuary_bellows({head,chest,l,r,h,d,lean}){
    mask(head,'iron','bare');head.ring('brass',[0,-.045,.11],.074,.061,.015);
    for(const s of sides){
      const lung=chest.sub([s*.16,h*.46,d*.67+lean*.54]);
      lung.ell('skin',[0,0,0],[.126,.20,.092]);
      for(let i=-1;i<=1;++i) bars(lung,[[s*.11,i*.082-.023,-.05],[s*.09,i*.082,.07],
        [-s*.057,i*.082+.041,.09]],'bone',.018);
    }
    r.rod('iron',[0,0,-.095],[.024,.05,.54],.064,.155,10);
    const bell=r.joint('BellowsMouth',[.024,.05,.545],'fixed');
    bell.ring('brass',[0,0,0],.15,.15,.019);
    bell.ell('ember',[0,0,-.006],[.112,.112,.013]);
    l.ell('hide',[0,0,0],[.124,.15,.125]);
  },
  glass_lecturer({head,r,l}){
    head.ell('skin',[0,.09,0],[.095,.18,.08]); halo(head);
    for(const s of sides){
      head.plate('glass',[[s*.05,-.11],[s*.16,.06],[s*.13,.30],[s*.09,.16],
        [s*.035,.12]],.046,.045);
    }
    r.rod('brass',[0,-.51,0],[0,.81,0],.025,.021);
    const lamp=r.joint('StaffLamp',[0,.95,0],'fixed');
    lamp.ring('teal',[0,0,0],.119,.159,.025);
    lamp.ring('brass',[0,0,0],.145,.145,.011,[.97,.09,0]);
    lamp.ell('ember',[0,0,0],[.045,.058,.046]);
    l.plate('wax',[[-.10,0],[.11,0],[.115,.22],[-.11,.20]],0,.025);
  },
  vestry_porter({head,chest,r,h}){
    mask(head,'bone','hood');
    const reliquary=chest.sub([0,h*.3,-.25]);
    reliquary.plate('hide',[[-.28,-.12],[.28,-.12],[.29,.38],[0,.64],[-.29,.38]],-.04,.34);
    for(const s of sides){
      bars(reliquary,[[s*.29,-.12,.145],[s*.29,.37,.145],[0,.64,.145]],'brass');
      bars(reliquary,[[s*.22,.58,-.10],[s*.27,.44,.10],[s*.20,.35,.18]],'bone',.043);
    }
    r.ring('iron',[0,-.14,.045],.136,.155,.035);
  },
  choir_twin({head,chest,h,lean,r}){
    mask(head,'wax','bare');head.ring('skin',[0,-.045,.109],.061,.053,.015);halo(head,.245);
    const twin=chest.joint('Cantor',[.18,h+.04,lean+.085],'jaw');
    mask(twin,'bone','bare');twin.ring('skin',[0,-.035,.113],.055,.068,.018);
    r.bell('brass',[0,-.12,0],.105,.15);
  },
  vesper_astronomer({head,chest,body,l,r,h}){
    head.ell('ember',[0,.043,0],[.103,.119,.091]);
    head.sub([0,-.07,.092]).arch(.135,.205,.011);
    for(const [rad,rot] of [[.21,[.04,-.63,.25]],[.255,[.1,.64,-.18]],
        [.234,[1.00,.33,.21]],[.204,[1.30,.11,-.29]]]){
      head.ring('brass',[0,.055,0],rad,rad,.012,rot);
    }
    for(const s of sides){
      head.rod('brass',[s*.12,.053,0],[s*.335,.10+s*.053,-.012],.010,.006);
      head.ell('brass',[s*.325,.098+s*.053,-.012],[.044,.041,.044]);
      const mantle=chest.sub([0,h-.016,-.055]);
      mantle.sheet('cloth',[[s*.016,.03,0],[s*.17,.091,.04],[s*.235,-.022,.043],
        [s*.227,-.33,-.06],[s*.31,-.39,-.14],[s*.26,-.67,-.18],[s*.14,-.56,-.16]]);
      body.sheet('cloth',[[s*.03,.14,-.08],[s*.15,.11,-.08],[s*.23,-.48,-.20],
        [s*.28,-.72,-.28],[s*.14,-.63,-.21],[s*.075,-.78,-.25]]);
    }
    head.sub([0,.24,0]).finial(.103,.020);
    r.rod('brass',[0,-.025,-.14],[0,.038,.21],.036,.053,8);
    const sight=r.joint('TelescopeLens',[0,.038,.21],'fixed');
    sight.ring('brass',[0,0,0],.054,.054,.011);
    sight.ell('teal',[0,0,-.003],[.043,.043,.009]);
    l.rod('brass',[0,-.05,.06],[0,-.29,.06],.006,.005,5);
    l.bell('brass',[0,-.39,.06],.046,.11);
  },
  night_cartographer({head,chest,l,r,h}){
    mask(head,'hide','beak');head.lens([-.079,.076,.11],.060);
    const div=chest.sub([0,h+.565,-.16]);
    div.ell('brass',[0,0,0],[.061,.061,.025]);
    for(const s of sides)div.rod('brass',[0,0,0],[s*.38,-.96,-.08],.037,.006);
    div.sheet('wax',[[-.20,-.42,-.04],[.21,-.43,-.05],[.23,-.77,-.07],
      [.10,-.71,-.07],[-.08,-.80,-.07],[-.21,-.64,-.06]]);
    r.rod('brass',[0,-.38,0],[0,.38,0],.019,.022);l.ring('iron',[0,0,.08],.087,.087,.015);
  },
  tithe_weight({head,chest,l,r,h}){
    head.plate('bone',[[-.16,-.08],[.18,-.10],[.16,.23],[-.10,.19]],0,.19);
    head.plate('iron',[[-.15,.045],[.14,.035],[.14,.077],[-.15,.09]],.10,.02);
    chest.joint('CalcifiedHeart',[-.13,h*.60,.19],'fixed').ell('skin',[0,0,0],[.142,.17,.107]);
    for(const s of sides)for(let i=0;i<3;++i)bars(chest,[[s*.30,h*.77-i*.075,.080],
      [s*.21,h*.59-i*.068,.215],[s*.111,h*.61-i*.077,.249]],'bone',.024);
    for(const hand of [l,r]){
      hand.rod('brass',[0,0,0],[0,-.19,.034],.016);
      hand.loft('iron',[[-.38,.035,.035],[-.32,.12,.12],[-.23,.102,.102],[-.19,.024,.024]],6);
    }
  },
  latch_bailiff({head,chest,l,r,h,d,lean}){
    mask(head,'iron','bare');
    for(const s of sides)head.plate('bone',[[s*.11,.05],[s*.17,.05],[s*.17,.24],
      [s*.126,.24],[s*.126,.169],[s*.11,.169]],.01,.06);
    const seal=chest.joint('WaxSeal',[0,h*.59,d*.91+lean*.7],'fixed');
    seal.ell('ember',[0,0,0],[.063,.069,.03]);
    seal.plate('wax',[[-.017,-.04],[.017,-.04],[.010,.014],[0,.035],
      [-.013,.014]],.029,.008);
    r.rod('brass',[0,-.12,0],[0,.57,0],.029,.04);
    const bit=r.joint('KeyTeeth',[0,.54,0],'fixed');
    bit.plate('iron',[[-.035,-.06],[.19,-.06],[.19,0],[.117,0],[.117,.05],[.17,.05],
      [.17,.13],[-.035,.13]],0,.065);
    const shield=l.sub([-.055,.1,.045]);
    shield.sub([0,.23,.06]).arch(.288,.22,.017);
    for(const s of [-1,0,1])shield.rod('iron',[s*.105,-.32,.05],[s*.105,.32,.05],.025,.03);
    for(const y of [-.23,.08,.28])shield.rod('brass',[-.145,y,.06],[.145,y,.06],.026);
  },
  wheel_penitent({head,r,l}){
    mask(head,'bone','hood');r.rod('hide',[0,-.24,0],[0,.38,0],.026);
    r.plate('iron',[[-.15,.49],[0,.32],[.14,.49],[.09,.59],[-.09,.59]],0,.025);
    hook(l,-.11,-.23,-.11);
  },
  urn_groom({head,r,l}){
    head.loft('glass',[[-.15,.066,.067],[-.093,.14,.12],[.02,.165,.13],
      [.138,.068,.071],[.18,.115,.10]],9);
    for(const s of sides)head.ring('brass',[s*.152,.04,.015],.056,.08,.015);
    head.lens([.035,.08,.086],.041,'bone');
    head.sub([0,.18,0]).finial(.107,.026);
    for(const s of sides)bars(head,[[s*.065,.031,.11],[s*.128,.09,.148],
      [s*.156,.115,.172]],'bone',.012);
    r.joint('Phial',[0,0,0],'fixed').loft('glass',[[-.14,.082,.055],[.035,.08,.061],[.082,.037,.037],[.14,.033,.033]],8);
    l.bell('brass',[0,-.13,0],.07,.085);
  },
  wax_arbitrator({head,r,l}){
    mask(head,'wax','bare');
    head.plate('iron',[[-.14,.035],[.14,.035],[.12,.095],[-.12,.102]],.094,.022);
    for(const i of [-1,0,1]){
      head.rod('brass',[i*.065,.12,0],[i*.095,.24-Math.abs(i)*.038,0],.012);
      head.ell('skin',[i*.095,.24-Math.abs(i)*.038,.012],[.046,.054,.025]);
    }
    r.rod('hide',[0,-.10,0],[0,.25,0],.027);
    r.rod('brass',[-.13,.24,0],[.13,.24,0],.077);
    l.rod('brass',[0,0,0],[0,-.12,.07],.05,.093);
  },
  quay_knocker({head,l,r}){
    mask(head,'iron','bare');head.ring('brass',[0,-.12,.132],.126,.13,.032);
    head.ell('skin',[0,-.036,.151],[.046,.115,.034]);
    for(const hand of [l,r])for(const s of sides)bars(hand,[[s*.082,.31,-.11],
      [s*.102,.15,.014],[s*.071,-.025,.10]],'skin',.023);
    for(const hand of [l,r]){
      hand.ell('iron',[0,-.035,.05],[.15,.13,.13]);
      for(let i=-1;i<=1;++i)hand.rod('brass',[i*.065,-.065,.11],[i*.065,.05,.13],.025);
    }
  },
  undertow_usher({head,l,r}){
    mask(head,'teal','bare');
    for(const s of sides){
      head.plate('teal',[[s*.07,-.06],[s*.28,.09],[s*.35,.22],[s*.19,.16],
        [s*.21,.27],[s*.07,.13]],.0,.032);
      for(let i=0;i<3;++i)head.rod('skin',[s*.098,-.063+.03*i,.089],[s*.17,-.038+.03*i,.076],.008);
    }
    r.rod('brass',[0,-.37,0],[0,.59,0],.023);
    for(const s of sides)bars(r,[[0,.55,0],[s*.10,.66,0],[s*.083,.82,.047]],'bone',.028);
    l.sheet('teal',[[0,0,0],[-.14,.07,.12],[-.09,-.09,.13],[0,-.14,.13]]);
  },
  velum_dancer({head,l,r}){
    mask(head,'wax','bare');
    head.sheet('cloth',[[-.10,.08,0],[-.17,.10,-.03],[-.25,-.28,-.05],[-.15,-.15,-.03]]);
    for(const [hand,s] of [[l,-1],[r,1]]){
      for(let i=0;i<6;++i){
        const a=-.42+i*.30;
        const point=t=>[s*Math.sin(t)*.57,-s*Math.cos(t)*.57,(Math.round((t+.42)/.30)%2)*.036];
        hand.sheet(s<0?'cloth':'teal',[[0,0,0],point(a),point(a+.30)]);
        hand.rod('brass',point(a),point(a+.30),.010,.008,5);
        hand.rod('bone',[0,0,0],point(a),.016,.006);
      }
    }
  },
  knuckle_pilgrim({head,chest,l,r,h,w,lean}){
    mask(head,'bone','beak');
    for(const s of sides)bars(chest,[[s*.045,h-.1,lean-.10],[s*w*.50,h+.17,lean-.02],
      [s*w*.88,h+.115,lean+.04],[s*w*1.1,h-.07,lean+.06]],'skin',.045);
    for(const hand of [l,r]){
      hand.ell('bone',[0,-.028,.088],[.12,.068,.17]);
      for(const s of sides)hand.rod('iron',[s*.063,-.038,.11],[s*.09,-.05,.23],.025,.01);
    }
  },
  mirrorgraft({head,r,l}){
    head.joint('SplitIris',[0,0,.11],'fixed').lens([0,0,0],.108,'skin');
    for(let i=-1;i<=1;++i){
      const p=[i*.193,.24-Math.abs(i)*.084,-.02];
      head.rod('skin',[i*.067,0,-.03],p,.036,.025);
      const mirror=head.joint('ChoirMirror'+(i+2),p,'ornament');
      mirror.ell('glass',[0,0,0],[.089,.128,.024],[0,i*.32,-i*.34]);
      mirror.ring('brass',[0,0,0],.092,.129,.013,[0,i*.32,-i*.34]);
    }
    for(const [hand,s] of [[l,-1],[r,1]])hand.plate('glass',
      [[-s*.08,-.12],[s*.125,-.19],[s*.195,.17],[s*.04,.31],[-s*.08,.108]],.06,.034);
  },
  scarlet_almoner({head,l,r}){
    mask(head,'wax','hood');
    const bowl=r.joint('CollectionBowl',[0,0,0],'fixed');
    bowl.loft('brass',[[-.10,.05,.045],[-.07,.105,.09],[.025,.18,.15]],10);
    bowl.ring('skin',[0,.027,0],.18,.15,.017,[Math.PI/2,0,0]);
    for(let i=0;i<4;++i)bowl.ell('brass',[.03+i*.017,.022-i*.043,.145+i*.013],
      [.036,.032,.012],[i*.22,.08,i*.10]);
    l.rod('iron',[0,0,0],[0,-.24,0],.012);
    l.bell('brass',[0,-.37,0],.072,.13);
  },
  ossuary_surrogate({head,chest,h,w,lean}){
    mask(head,'bone','bare');
    head.ring('skin',[0,-.135,.075],.075,.04,.014);
    halo(head,.144);
    const yoke=chest.sub([0,h+.40,-.08]);
    yoke.rod('brass',[-.37,0,0],[.37,0,0],.024);
    for(const i of [-1,0,1])yoke.ring('brass',[i*.12,.035,0],.055,.043,.010);
    for(const s of sides){
      yoke.rod('hide',[s*.35,0,0],[s*.36,-.64,.10],.008,.007,5);
      yoke.rod('hide',[s*.105,0,0],[s*.089,-.27,.07],.008,.007,5);
      const palm=exoArm(chest,s,h,w,lean);
      bill(palm,s*.14,.28,.08);
      for(let i=0;i<3;++i){
        bars(chest,[[s*.06,h*.18+i*.102,-.09],[s*w,h*.26+i*.10,.034],
          [s*.035,h*.21+i*.10,.168]],'bone',.021);
      }
    }
  },
};

export function buildDenizen(id,k){
  if(Object.hasOwn(oddBodies,id)){
    oddBodies[id](new Figure(k));
    return true;
  }
  if(!Object.hasOwn(people,id))return false;
  const profile=people[id];
  const rig=human(new Figure(k,profile[0]),id,profile);
  regalia[id](rig);
  return true;
}
