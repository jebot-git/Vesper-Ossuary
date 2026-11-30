// Ward supplies are measured in metres. Upright pickups rest on Y=0; the
// backpack and belt accessories use the pack-local pivots in vr_inventory.
import { AnimationClip, QuaternionKeyframeTrack, VectorKeyframeTrack, Quaternion, Euler, BoxGeometry, TorusGeometry } from 'three';

const pi=Math.PI, root='root';
function box(k,b,m,c,d,rot=[0,0,0]){
  const g=new BoxGeometry(...d);
  g.rotateX(rot[0]).rotateY(rot[1]).rotateZ(rot[2]).translate(...c);k.add(b,m,g);
}
function turn(k,id,parent,p){k.joint(id,parent,...p,'fitting');return id;}
function path(k,b,m,points,r,sides=6){
  for(let i=1;i<points.length;i++)k.rod(b,m,points[i-1],points[i],r,r,sides);
}
function round(k,b,m,c,rx,rz,tube){k.ring(b,m,c,[rx,rz],tube,[pi/2,0,0]);}
// Fine twisted wire and narrow edgings need fewer radial subdivisions than
// the wrist-sized rings used on monsters and armour.
function fillet(k,b,m,c,rx,ry,tube,flat=false){
  const g=new TorusGeometry(rx,tube,3,12);
  g.scale(1,ry/rx,1);
  if(flat)g.rotateX(pi/2);
  k.add(b,m,g.translate(...c));
}
function quatrefoil(k,b,c,size,flat=false){
  const point=t=>{
    const r=size*(.72+.28*Math.cos(4*t)),x=r*Math.cos(t),y=r*Math.sin(t);
    return [c[0]+x,c[1]+(flat?0:y),c[2]+(flat?y:0)];
  };
  const pts=Array.from({length:17},(_,i)=>point(i*pi/8));
  k.sheet(b,'teal',pts.slice(0,-1));
  for(let i=1;i<pts.length;i++)k.rod(b,'brass',pts[i-1],pts[i],size*.07,size*.07,4);
}
function vessel(k,b,m,levels,sides=10){
  const loops=levels.map(([y,x,z,cx=0])=>Array.from({length:sides},(_,i)=>{
    const a=2*pi*i/sides;return [cx+x*Math.cos(a),y,z*Math.sin(a)];
  }));
  for(let j=1;j<loops.length;j++)for(let i=0;i<sides;i++){
    const n=(i+1)%sides; k.sheet(b,m,[loops[j-1][i],loops[j][i],loops[j][n],loops[j-1][n]]);
  }
  k.sheet(b,m,loops[0]);k.sheet(b,m,loops.at(-1).slice().reverse());
}
function plate(k,b,m,xy,z,depth){
  const front=xy.map(([x,y])=>[x,y,z]),back=xy.map(([x,y])=>[x,y,z-depth]);
  k.sheet(b,m,front);k.sheet(b,m,back.slice().reverse());
  for(let i=0;i<front.length;i++){
    const n=(i+1)%front.length;k.sheet(b,m,[front[i],back[i],back[n],front[n]]);
  }
}
function motion(k,b,name,angle=[0,0,0],offset=[0,0,0]){
  const bone=k.parts.get(b).bone, at=[0,.22,.50,.76,1.05], mix=[0,.22,1,.86,0], tracks=[];
  if(angle.some(Boolean))tracks.push(new QuaternionKeyframeTrack(bone.uuid+'.quaternion',at,mix.flatMap(
    t=>new Quaternion().setFromEuler(new Euler(...angle.map(v=>t*v))).toArray())));
  if(offset.some(Boolean))tracks.push(new VectorKeyframeTrack(bone.uuid+'.position',at,mix.flatMap(t=>bone.position.toArray().map((v,i)=>v+t*offset[i]))));
  return new AnimationClip(name,at.at(-1),tracks);
}

function phial(k){
  vessel(k,root,'glass',[[0,.022,.019],[.018,.039,.031],[.074,.053,.039],[.122,.028,.024],[.134,.015,.014],[.159,.015,.014]],8);
  fillet(k,root,'brass',[0,.130,0],.020,.018,.0032,true);
  for(const s of [-1,1])path(k,root,'brass',[[s*.016,.133,0],[s*.037,.098,.015],[s*.037,.067,.023]],.0023);
  const b=turn(k,'Stopper',root,[0,.157,0]);
  vessel(k,b,'velvet',[[.153,.013,.013],[.168,.019,.017],[.180,.017,.017],[.188,.010,.011]],8);
  fillet(k,root,'brass',[0,.159,0],.019,.017,.0028,true);
  for(const s of [-1,1])k.sheet(root,'brass',[[s*.034,.024,.019],[s*.027,.080,.032],[s*.016,.112,.026],[s*.031,.077,.034]]);
  k.ell(root,'cloth',[0,.084,.035],[.011,.015,.004]);
  return motion(k,b,'uncork',[0,.32,.08],[0,.030,0]);
}
function lantern(k){
  vessel(k,root,'iron',[[0,.043,.037],[.011,.064,.049],[.027,.052,.043]],6);
  for(const s of [-1,1])k.sheet(root,'glass',[[s*.040,.030,-.012],[s*.046,.077,-.019],
    [s*.033,.126,-.010],[s*.027,.123,-.027],[s*.034,.074,-.033],[s*.031,.028,-.024]]);
  vessel(k,root,'brass',[[.024,.018,.016],[.034,.022,.019],[.040,.014,.012]],8);
  k.ell(root,'ember',[0,.062,0],[.014,.027,.016]);
  k.rod(root,'wax',[0,.056,.014],[.005,.086,.011],.007,.0005,7);
  for(let i=0;i<6;i++){
    const t=pi*i/3,x=Math.cos(t),z=Math.sin(t);
    path(k,root,'brass',[[x*.054,.019,z*.047],[x*.059,.084,z*.045],[x*.040,.135,z*.032]],.0036);
  }
  vessel(k,root,'iron',[[.129,.054,.044],[.141,.057,.046],[.155,.035,.030],[.168,.024,.022]],8);
  const b=turn(k,'Bail',root,[0,.149,0]);
  path(k,b,'brass',[[-.045,.149,0],[-.053,.192,0],[-.029,.226,0],[0,.238,0],[.029,.226,0],[.053,.192,0],[.045,.149,0]],.004);
  return motion(k,b,'swing_bail',[.70,0,0]);
}
function suture(k){
  const b=turn(k,'Bobbin',root,[0,.048,0]);
  vessel(k,b,'bone',[[.008,.037,.035],[.018,.040,.037],[.023,.022,.022],[.074,.022,.022],[.079,.04,.037],[.090,.035,.034]],10);
  for(let i=0;i<7;i++)fillet(k,b,i%3?'cloth':'velvet',[0,.028+i*.0068,0],.031,.030,.0034,true);
  for(let j=0;j<6;j++){
    const a=pi*j/3;
    path(k,b,'cloth',[[.031*Math.cos(a),.031,.031*Math.sin(a)],
      [.033*Math.cos(a+.45),.050,.033*Math.sin(a+.45)],[.031*Math.cos(a+.9),.070,.031*Math.sin(a+.9)]],.0018,4);
  }
  path(k,root,'steel',[[.030,.075,.002],[.042,.077,.008],[.045,.064,.018],[.038,.055,.023],[.029,.053,.025]],.0016);
  return motion(k,b,'pay_out_thread',[0,1.32,0]);
}
function incense(k){
  vessel(k,root,'brass',[[0,.034,.034],[.007,.047,.047],[.015,.035,.035],[.022,.030,.030]],10);
  const b=turn(k,'Incense',root,[0,.020,0]);
  vessel(k,b,'hide',[[.021,.027,.027],[.049,.023,.024],[.092,.013,.013],[.117,.005,.005]],9);
  k.rod(b,'ember',[0,.114,0],[0,.125,0],.006,.001,8);
  for(let i=0;i<3;i++)round(k,b,'wax',[0,.037+.016*i,0],.024-i*.003,.024-i*.003,.0015);
  return motion(k,b,'lift_incense',[],[0,.025,0]);
}
function purse(k){
  vessel(k,root,'leather',[[-.001,.025,.021],[.019,.051,.040],[.065,.059,.041],[.092,.041,.030],[.106,.023,.019],[.128,.032,.024]],9);
  round(k,root,'brass',[0,.105,0],.024,.020,.0026);
  const b=turn(k,'Cord',root,[.018,.106,.010]);
  path(k,b,'cloth',[[.018,.105,.011],[.037,.115,.016],[.048,.084,.018],[.040,.064,.020]],.0027);
  k.ell(b,'bone',[.040,.061,.020],[.005,.009,.005]);
  k.ell(root,'wax',[0,.065,.040],[.014,.016,.004]);
  return motion(k,b,'loosen_cord',[.15,0,-.8]);
}
function stone(k){
  const b=turn(k,'Hone',root,[0,.022,0]);
  const outline=[[-.083,.016],[-.070,.002],[.062,.002],[.077,.016],[.061,.045],[-.051,.055]];
  plate(k,b,'iron',outline,.019,.039);
  for(let j=0;j<4;j++)path(k,b,'steel',[[-.041+j*.022,.010,.0193],[-.020+j*.020,.040,.0195]],.00065,4);
  path(k,b,'leather',[[-.073,.022,0],[-.083,.033,.008],[-.086,.044,.003],[-.067,.036,-.002]],.0024);
  return motion(k,b,'inspect_edge',[.55,0,.08]);
}
function patch(k){
  const b=turn(k,'Patch',root,[-.046,.024,0]);
  for(let i=0;i<3;i++)box(k,i===2?b:root,i===1?'cloth':'leather',[0,.008+i*.009,0],[.095-i*.003,.009,.075],[0,(i-1)*.09,0]);
  const pts=[[-.042,.031,-.029],[.038,.031,-.029],[.039,.031,.030],[-.038,.031,.031]];
  path(k,b,'brass',pts.concat([pts[0]]),.0013);
  for(const x of [-.03,.03])for(const z of [-.021,.021])k.ell(b,'brass',[x,.032,z],[.0035,.0024,.0035]);
  quatrefoil(k,b,[0,.033,0],.012,true);
  return motion(k,b,'peel_patch',[0,0,.48]);
}
function key(k){
  const b=turn(k,'Key',root,[0,.110,0]);
  k.rod(b,'brass',[0,.005,0],[0,.116,0],.006,.008,8);
  const arch=[[-.007,.110,0],[-.034,.130,0],[-.035,.149,0],[-.016,.171,0],[0,.181,0],[.016,.171,0],[.035,.149,0],[.034,.130,0],[.007,.110,0]];
  path(k,b,'brass',arch,.0053,7);
  k.rod(b,'glass',[0,.134,0],[0,.161,0],.010,.002,5);
  for(const [y,x] of [[.014,.031],[.026,.022],[.038,.028]])box(k,b,'iron',[x*.5,y,0],[x,.008,.011]);
  return motion(k,b,'turn_key',[0,pi*.52,0]);
}
function register(k){
  box(k,root,'parchment',[0,.082,0],[.118,.156,.031]);
  box(k,root,'velvet',[0,.084,-.018],[.13,.166,.008]);
  const b=turn(k,'Cover',root,[-.062,.084,.018]);
  box(k,b,'cloth',[0,.084,.021],[.13,.169,.007]);box(k,root,'leather',[-.062,.083,0],[.009,.168,.041]);
  for(const x of [-.052,.052])for(const y of [.013,.155])box(k,b,'brass',[x,y,.026],[.018,.015,.003]);
  k.ring(b,'brass',[.004,.089,.027],[.024,.033],.0025);
  k.ell(b,'cloth',[.004,.089,.028],[.013,.016,.0028]);
  return motion(k,b,'open_register',[0,-1.10,0]);
}
function pass(k){
  plate(k,root,'parchment',[[-.052,.005],[.048,0],[.050,.143],[.033,.164],[-.051,.154]],.002,.005);
  const b=turn(k,'WaxSeal',root,[.012,.093,.005]);
  k.ell(b,'cloth',[.010,.076,.007],[.020,.022,.005]);k.ring(b,'brass',[.010,.076,.012],[.012,.013],.0019);
  for(const s of [-1,1])k.sheet(b,'velvet',[[s*.010,.073,.007],[s*.020,.028,.005],[s*.005,.038,.005],[s*.002,.069,.007]]);
  for(let i=0;i<4;i++)box(k,root,'hide',[-.004,.109+.009*i,.0025],[.059-.010*(i%3),.0014,.001]);
  return motion(k,b,'break_seal',[-.37,0,.17],[0,0,.013]);
}
function coin(k){
  const b=turn(k,'Medallion',root,[0,.049,0]);
  k.rod(b,'brass',[0,.049,-.004],[0,.049,.004],.048,.048,16);
  k.ring(b,'iron',[0,.049,.004],[.040,.040],.0023);
  k.ell(b,'bone',[0,.050,.006],[.015,.022,.003]);
  for(const s of [-1,1])k.sheet(b,'cloth',[[s*.005,.053,.009],[s*.009,.050,.010],[s*.005,.047,.009]]);
  return motion(k,b,'inspect_reverse',[0,pi*.87,0]);
}

const loads={
  plain:['brass',3],heavy:['steel',4],cinder:['ember',5],bile:['ceramic',6],aether:['ceramic',8]
};
function cartridge(k,b,kind,origin,vertical=false,simple=false){
  const [m,sides]=loads[kind], [x,y,z]=origin;
  // Alchemical nose markings carry the same elemental colors as the belt
  // pockets. A pale glaze allows the violet and bile-green hues to read.
  if(kind==='bile')k.tints.ceramic=[.34,.81,.09];
  if(kind==='aether')k.tints.ceramic=[.65,.20,.94];
  if(kind==='cinder')k.tints.ember=[1,.56,.22];
  const loc=(ax,along,side)=>vertical?[x+ax,y+along,z+side]:[x+ax,y+side,z-along];
  const band=(lo,hi,base,tip,mat,n=8)=>k.rod(b,mat,loc(0,lo,0),loc(0,hi,0),base,tip,n);
  band(-.017,.006,.0078,.0072,kind==='heavy'?'iron':'brass',simple?6:10);
  if(!simple){band(-.017,-.014,.009,.009,'brass');band(.005,.008,.0084,.0084,'steel');}
  const tips={plain:[.006,.014,.020],heavy:[.006,.014,.018],cinder:[.006,.012,.022],bile:[.006,.016,.025],aether:[.006,.014,.028]}[kind];
  band(tips[0],tips[1],.006,kind==='heavy'?.010:.0085,m,sides+1);
  band(tips[1],tips[2],kind==='heavy'?.010:.0085,kind==='heavy'?.0052:.001,m,sides+1);
  if(kind==='cinder'&&!simple)for(const s of [-1,1])k.rod(b,m,loc(s*.003,.011,0),loc(s*.006,.019,.001),.003,.0004,5);
}
function ammunition(k,id){
  if(id.startsWith('round_')){
    const b=turn(k,'Cartridge',root,[0,0,0]);cartridge(k,b,id.slice(6),[0,0,0]);
    return motion(k,b,'inspect_round',[0,0,1.35]);
  }
  const kind=id.split('_')[0];
  box(k,root,'wood',[0,.009,0],[.115,.018,.067]);
  for(const s of [-1,1]){
    box(k,root,'wood',[s*.054,.024,0],[.008,.035,.068]);
    box(k,root,'brass',[s*.055,.025,0],[.011,.005,.071]);
    box(k,root,'wood',[0,.021,s*.031],[.112,.025,.006]);
  }
  for(const x of [-.017,.017])box(k,root,'leather',[x,.025,0],[.003,.021,.058]);
  const lid=turn(k,'Lid',root,[0,.042,-.032]);
  box(k,lid,'wood',[0,.060,-.034],[.116,.039,.004]);
  box(k,lid,'brass',[0,.078,-.033],[.116,.004,.005]);
  box(k,root,'velvet',[0,.019,0],[.105,.003,.055]);
  for(const s of [-1,1]) {
    k.rod(root,'brass',[s*.028,.041,-.030],[s*.045,.041,-.030],.004,.004,8);
    const x=s*.049;
    path(k,lid,'brass',[[x,.043,-.030],[x,.065,-.030],[s*.043,.074,-.030],[s*.023,.074,-.030]],.0017,4);
  }
  if(id!=='munition_casket'){
    quatrefoil(k,lid,[0,.059,-.030],.009);
    for(const x of [-.034,0,.034])for(const z of [-.013,.013])
      cartridge(k,root,kind,[x,.042,z],true,true);
  }
  return motion(k,lid,'close_casket',[1.42,0,0]);
}
function pouch(k){
  // Open top with a turned-over welt; the belt loop sits on the back.
  const outline=[[-.033,.010],[.025,.012],[.034,-.004],[.029,-.032],[.012,-.043],[-.020,-.040],[-.035,-.024]];
  plate(k,root,'leather',outline,.017,.039);
  const b=turn(k,'Lip',root,[0,.015,-.018]);
  round(k,b,'brass',[0,.019,.001],.033,.021,.0028);
  k.ell(b,'iron',[0,.016,.001],[.029,.002,.018]);
  path(k,root,'hide',[[-.018,.005,-.019],[-.018,.029,-.028],[.015,.029,-.028],[.015,.004,-.019]],.004);
  box(k,root,'brass',[0,-.005,.019],[.016,.010,.003]);
  return motion(k,b,'open_purse',[.28,0,0],[0,.006,0]);
}
function sack(k){
  // +Z is the storage face; retain the mechanical grab point at Y=.177.
  const outline=(w,h,z,cy=-.052)=>[[-.73*w,cy-h,z],[.74*w,cy-h,z],[w,cy-.81*h,z],
    [w,cy+.66*h,z],[.78*w,cy+h,z],[-.76*w,cy+h,z],[-w,cy+.65*h,z],[-w,cy-.81*h,z]];
  const outer=outline(.178,.229,.026),mid=outline(.173,.220,-.105),back=outline(.123,.176,-.180),
    rim=outline(.150,.206,.034),lining=outline(.138,.194,-.010);
  function seam(a,b,m){for(let i=0;i<a.length;i++){let j=(i+1)%a.length;k.sheet(root,m,[a[i],a[j],b[j],b[i]]);}}
  seam(back,mid,'leather');seam(mid,outer,'cloth');seam(outer,rim,'leather');seam(rim,lining,'hide');
  k.sheet(root,'velvet',lining);k.sheet(root,'leather',back.slice().reverse());
  for(const s of [-1,1]){
    path(k,root,'leather',[[s*.098,.116,-.124],[s*.118,.073,-.181],[s*.13,-.10,-.220],[s*.108,-.193,-.130]],.016,6);
    const x=s*.174;
    box(k,root,'leather',[x,-.106,-.047],[.052,.13,.080],[0,s*.09,s*.05]);
    box(k,root,'cloth',[x,-.052,-.040],[.056,.031,.082]);
    box(k,root,'brass',[x,-.061,.001],[.018,.016,.005]);
    path(k,root,'brass',[[s*.138,.12,.024],[s*.158,.147,.014],[s*.151,.163,.004]],.0037);
  }
  path(k,root,'leather',[[-.082,.131,0],[-.068,.177,0],[.068,.177,0],[.082,.131,0]],.009,8);
  box(k,root,'brass',[-.079,.138,.006],[.018,.025,.009]);
  const map=turn(k,'Survey',root,[0,.191,0]);
  plate(k,map,'parchment',[[-.152,.193],[.150,.193],[.157,.302],[.140,.328],[-.147,.332]],.011,.005);
  // Ink a few angular aisles and the crimson seal onto the folded survey.
  for(const route of [[[-.113,.293],[-.024,.293],[-.024,.235],[.043,.235]],
    [[-.079,.214],[-.079,.264],[.092,.264],[.092,.306]],
    [[.017,.307],[.062,.307],[.062,.282],[.125,.282]]])
    path(k,map,'hide',route.map(([x,y])=>[x,y,.012]),.0017,4);
  k.ell(map,'cloth',[.095,.246,.013],[.009,.009,.002]);
  return motion(k,map,'fold_survey',[-1.77,0,0]);
}

const items={mercy_phial:phial,pilgrim_lantern:lantern,suture_spool:suture,incense_cone:incense,
  salt_purse:purse,sharpening_stone:stone,armour_patchwork:patch,lancet_key:key,wake_register:register,
  wax_pass:pass,mourning_coin:coin,bullet_pouch:pouch,trail_sack:sack};
export function buildItem(row,k){
  const build=items[row.id];
  if(!build&&!row.id.startsWith('round_')&&!row.id.endsWith('_cartridges')&&row.id!=='munition_casket')throw Error(row.id);
  const clip=build?build(k):ammunition(k,row.id);
  return {clips:[clip]};
}
