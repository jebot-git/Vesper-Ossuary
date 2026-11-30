// Freestanding figures face +Z. The ocular masonry has a fixed plinth.
const PI=Math.PI;
function panel(k,b,m,lower,upper,width,hem){
  k.sheet(b,m,[[lower[0]-hem,lower[1],lower[2]],[lower[0]+hem,lower[1],lower[2]],
    [upper[0]+width,upper[1],upper[2]],[upper[0]-width,upper[1],upper[2]]]);
}
function arm(k,s,torso,x,y,d,metal='brass',thick=.055){
  const n=s<0?'L':'R',u='Shoulder'+n,f='Elbow.'+n;
  const a=[s*x,y,d],b=[s*(x+.17),y-.31,d+.06],c=[s*(x+.19),y-.62,d+.18];
  k.joint(u,torso,...a,'arm'+n);k.joint(f,u,...b,'arm'+n);
  k.rod(u,'bone',a,b,thick*1.6,thick);k.ell(f,metal,b,[thick*1.5,thick*1.5,thick*1.5]);
  k.rod(f,metal,b,c,thick*1.28,thick*.65);k.ell(f,'bone',c,[thick,thick*1.2,thick*.72]);
  for(let i=0;i<4;i++)k.rod(f,'bone',[c[0]+(i-1.5)*.022,c[1],c[2]], [c[0]+(i-1.5)*.031,c[1]-.13+(i%3)*.012,c[2]+.033],.013,.005);
  return f;
}

function warden(k){
  k.joint('Chest','root',0,1.22,0,'body');k.joint('Bell','Chest',0,1.77,.07,'head');
  for(const s of [-1,1]){
    k.joint('Boot'+s,'Chest',s*.15,.87,0,s<0?'legL':'legR');
    k.rod('Boot'+s,'hide',[s*.15,.87,0],[s*.19,.10,0],.14,.10);
    k.ell('Boot'+s,'bone',[s*.19,.09,.07],[.12,.09,.19]);
    arm(k,s,'Chest',.31,1.59,.01);
  }
  k.ell('Chest','cloth',[0,1.35,0],[.42,.37,.22]);
  for(let i=0;i<12;i++){
    const a=2*PI*i/12,b=2*PI*(i+1)/12;
    const p=(t,y,r)=>[r*Math.cos(t),y,r*.64*Math.sin(t)];
    k.sheet('Chest',i%4===0?'wax':'cloth',[p(a,.07+.06*(i%3),.50),p(b,.05+.05*(i%4),.54),p(b,1.38,.31),p(a,1.38,.31)]);
    if(i%2===0)k.rod('Chest','brass',p(a,.14,.51),p(a,1.24,.34),.008,.012);
  }
  // Overlapping mantle gores make the shoulder line broad and broken, with
  // an asymmetric gap exposing the front of the bell to the folding tissue.
  for(const sign of [-1,1]){
    for(let j=0;j<4;j++){
      const a=sign*(.10+j*.070), tip=sign*(.22+j*.062);
      k.sheet('Chest',j%3===1?'wax':'cloth',[[a,1.72,.025],[a+sign*.10,1.66,.007],
        [tip+sign*.085,1.28+(j%2)*.08,.12],[tip,1.37+(j%2)*.08,.20]]);
      k.rod('Chest','brass',[a,1.70,.04],[tip,1.38+(j%2)*.08,.20],.010,.006,5);
    }
    const elbow='Elbow.'+(sign<0?'L':'R');
    for(let j=0;j<3;j++){
      const x=sign*(.48+j*.006),y=1.26-j*.068;
      k.rod(elbow,j%2?'brass':'wax',[x,y,.07+j*.031],[x,y-.067,.096+j*.031],.084-j*.007,.075-j*.007,8);
    }
    for(let j=0;j<2;j++){
      const x=sign*(.075+j*.10);
      k.sheet('Chest',j?'cloth':'wax',[[x,1.31,.216],[x+sign*.08,1.32,.198],
        [x+sign*.115,.16+j*.10,.30],[x+sign*.02,.075+j*.10,.33]]);
    }
  }
  for(let i=0;i<4;i++){
    const x=-.13+.086*i,drop=.04*Math.sin(Math.PI*i/3);
    k.ring('Chest','brass',[x,1.31-drop,.231],[.038,.029],.008,[0,i%2?.77:-.25,0]);
  }
  k.rod('Chest','brass',[.10,1.26,.24],[.13,1.04,.26],.009,.009);
  k.ring('Chest','brass',[.13,1.01,.265],[.042,.05],.011);
  // A bell seen from grid height needs a visible waist and crown. The lip
  // points down and forwards, with the two folds emerging from its dark bore.
  const rings=[
    [.075,2.24,-.053],[.147,2.18,-.018],[.160,2.05,.035],
    [.183,1.96,.088],[.266,1.82,.162],[.277,1.80,.177]
  ];
  const point=([r,y,z],t)=>[r*Math.cos(t),y+r*.48*Math.sin(t),z+r*.86*Math.sin(t)];
  for(let i=0;i<14;i++){
    const a=2*PI*i/14,b=2*PI*(i+1)/14;
    for(let j=0;j<rings.length-1;j++){
      k.sheet('Bell',j===2&&i%3===0?'iron':'brass',
        [point(rings[j],a),point(rings[j],b),point(rings[j+1],b),point(rings[j+1],a)]);
    }
    if(i%2===0)k.rod('Bell','wax',point(rings[1],a),point(rings[3],a),.008,.006,5);
  }
  k.ell('Bell','brass',[0,2.235,-.054],[.08,.026,.078]);
  k.ell('Bell','iron',[0,1.86,.155],[.228,.045,.211],[-.45,0,0]);
  k.ring('Bell','brass',[0,2.30,-.058],[.052,.064],.015);
  for(const s of [-1,1]){
    k.rod('Bell','skin',[s*.079,1.86,.209],[s*.073,1.41+.07*s,.27],.044,.015);
    k.ell('Bell','skin',[s*.073,1.43+.07*s,.27],[.029,.075,.024]);
  }
}
function visitor(k){
  k.joint('Lantern','root',0,1.3,0,'body');
  k.rod('Lantern','brass',[0,.99,0],[0,1.55,0],.24,.23,8);
  k.rod('Lantern','iron',[0,1.55,0],[0,1.90,0],.35,.015,8);
  for(let i=0;i<4;i++){
    const t=i*PI/2,x=Math.sin(t),z=Math.cos(t);
    k.ell('Lantern','bone',[x*.22,1.30,z*.22],[.145,.23,.11],[0,t,0]);
    k.ell('Lantern','wax',[x*.32,1.29,z*.32],[.05,.076,.045]);
    for(const s of [-1,1])k.ell('Lantern','iron',[x*.31+s*z*.065,1.35,z*.31-s*x*.065],[.034,.021,.028]);
    k.rod('Lantern','brass',[x*.24,1.55,z*.24],[0,1.91,0],.018,.007);
  }
  for(let i=0;i<6;i++){
    const t=(i+.33)*PI/3,x=Math.cos(t),z=Math.sin(t),a=[x*.2,1.12,z*.2],b=[x*.56,1.49,z*.56],c=[x*.69,.89,z*.69];
    const n='Arm'+i;k.joint(n,'Lantern',...a,i%2?'armR':'armL');
    k.rod(n,'brass',a,b,.052,.034);k.ell(n,'wax',b,[.057,.057,.057]);k.rod(n,'bone',b,c,.057,.007);
  }
  k.joint('Pendulum','Lantern',0,.99,0,'tail');
  k.rod('Pendulum','brass',[0,.98,0],[0,.57,0],.021,.012);
  k.ell('Pendulum','teal',[0,.51,0],[.125,.12,.125]);k.ring('Pendulum','brass',[0,.50,0],[.128,.128],.013,[PI/2,0,0]);
}
function oculus(k){
  k.joint('Housing','root',0,.60,0,'fixed');
  k.sheet('Housing','iron',[[-.57,.04,0],[.57,.04,0],[.57,.94,0],[0,1.66,0],[-.57,.94,0]]);
  for(const s of [-1,1]){
    for(let i=0;i<3;i++){
      const x=s*(.45+.052*i);
      k.rod('Housing',i%2?'bone':'wax',[x,.04,-i*.03],[x,.96,-i*.03],.042,.054,6);
      k.rod('Housing','bone',[x,.96,-i*.03],[0,1.52+i*.06,-i*.03],.055,.03,6);
    }
  }
  for(const s of [-1,1]){
    const name=s<0?'Emitter.L':'Emitter.R',p=[s*.43,.74,.17];
    k.joint(name,'Housing',...p,'fixed');
    k.ell(name,'brass',p,[.070,.081,.063]);
    k.ell(name,'ember',[p[0],p[1],.227],[.036,.045,.023]);
  }
  k.joint('Lens','Housing',0,.76,.13,'head');k.ell('Lens','ember',[0,.76,.17],[.31,.29,.15]);
  k.ring('Lens','brass',[0,.76,.30],[.105,.115],.024);k.ell('Lens','iron',[0,.76,.321],[.04,.105,.024]);
  for(const s of [-1,1]){
    const n=s>0?'UpperLid':'LowerLid';
    k.joint(n,'Housing',0,.76+s*.18,.10,s>0?'jaw':'weapon');
    const pts=[[-.42,.76,.22],[-.25,.76+s*.15,.27],[0,.76+s*.19,.31],[.25,.76+s*.15,.27],[.42,.76,.22],[0,.76+s*.48,.08]];
    k.sheet(n,'wax',pts);for(let i=0;i<4;i++)k.rod(n,'brass',pts[i],pts[i+1],.028,.023);
  }
}
function mimic(k){
  k.joint('Coffer','root',0,.32,0,'body');k.joint('Hinge','Coffer',0,.48,-.23,'jaw');
  for(const [b,low,high,back,front] of [['Coffer',.19,.49,-.25,.25],['Hinge',.52,.73,-.25,.23]]){
    for(const s of [-1,1]){
      panel(k,b,'cloth',[0,low,s*front],[0,high,s*front],.42,.42);
      k.sheet(b,'hide',[[s*.42,low,back],[s*.42,low,front],[s*.42,high,front],[s*.42,high,back]]);
      k.rod(b,'brass',[s*.42,high,back],[s*.42,high,front],.026,.026);
    }
    k.sheet(b,b==='Hinge'?'cloth':'hide',[[-.42,high,back],[.42,high,back],[.42,high,front],[-.42,high,front]]);
    k.rod(b,'brass',[-.43,high,front],[.43,high,front],.026,.026);
  }
  k.joint('Keyhole','Hinge',0,.59,.255,'head');
  k.ell('Keyhole','brass',[0,.59,.255],[.077,.104,.022]);k.ell('Keyhole','ember',[0,.60,.28],[.025,.043,.012]);
  for(let i=-4;i<=4;i++)for(const s of [-1,1])k.rod(s<0?'Hinge':'Coffer','bone',[i*.076,s<0?.535:.47,.244],[i*.076+.015,s<0?.49:.505,.269],.020,.001);
  for(const x of [-1,1])for(const z of [-1,1]){
    const b='Foot'+x+z;k.joint(b,'Coffer',x*.33,.24,z*.18,x*z<0?'legL':'legR');
    k.rod(b,'brass',[x*.33,.24,z*.18],[x*.54,.19,z*.26],.037,.030);
    k.rod(b,'iron',[x*.54,.19,z*.26],[x*.60,.015,z*.34],.033,.008);
  }
}
function double(k){
  k.joint('Spine','root',0,1.05,0,'body');k.joint('Mirror','Spine',0,1.56,0,'head');
  k.ell('Spine','bone',[0,1.32,0],[.235,.278,.139]);k.ell('Spine','wax',[0,1.02,0],[.16,.14,.13]);
  k.ell('Mirror','glass',[0,1.67,0],[.129,.166,.125]);
  k.sheet('Mirror','iron',[[-.11,1.71,.075],[-.032,1.68,.133],[.022,1.75,.107],[-.048,1.81,.047]]);
  for(const s of [-1,1]){
    arm(k,s,'Spine',.18,1.48,0,'brass',.043);
    const n='Leg'+s,a=[s*.11,1,0],b=[s*.13,.55,.033],c=[s*.16,.085,0];
    k.joint(n,'Spine',...a,s<0?'legL':'legR');k.rod(n,'bone',a,b,.101,.064);k.ell(n,'brass',b,[.066,.066,.066]);k.rod(n,'wax',b,c,.067,.038);
    k.ell(n,'bone',[c[0],.064,.063],[.062,.058,.113]);panel(k,'Spine','cloth',[s*.19,s<0?.26:.52,-.035],[s*.14,1.05,.082],.068,.095);
  }
}
export function buildSpecial(id,k){
  const recipe={warden,last_visitor:visitor,widows_oculus:oculus,mimic,doppelganger:double}[id];
  if(!recipe)return false;
  recipe(k);return true;
}
