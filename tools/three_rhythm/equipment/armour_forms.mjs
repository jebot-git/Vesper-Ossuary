// Coordinates follow the avatar. Forward is -Z and all dimensions are in metres.
import { BufferGeometry, Float32BufferAttribute, Vector3 } from 'three';

export const sides = [-1,1];
export const markSide = s => s<0?'L':'R';
export const mix = (a,b,t) => a.map((x,i)=>x+(b[i]-x)*t);
export const add = (a,b) => a.map((x,i)=>x+b[i]);
const tau = Math.PI*2;

// Continuous UVs around the full circumference of a woven or forged shell.
// Each section is [height, half width, half depth, lateral shift, fore/aft shift].
// An optional notch omits the front panels to leave a real open face or skirt slit.
export function shell(k,b,mat,rows,n=12,{origin=[0,0,0],notch,pleat=0,cap=false}={}) {
  const positions=[],uv=[],indices=[];
  const rings=rows.map(([y,w,d,x=0,z=0],j)=>Array.from({length:n+1},(_,i)=>{
    const a=i*tau/n, fold=(i%2===0?1:-1)*pleat*(1-j/(rows.length-1));
    return [origin[0]+x+(w+fold)*Math.sin(a),origin[1]+y,origin[2]+z-(d+fold)*Math.cos(a)];
  }));
  rings.forEach((ring,j)=>ring.forEach((p,i)=>{
    positions.push(...p); uv.push(i/n,j/(rows.length-1));
  }));
  for(let j=1;j<rows.length;j++)for(let i=0;i<n;i++){
    if(notch && notch(j-1,Math.min(i+.5,n-i-.5)*tau/n))continue;
    const lo=(j-1)*(n+1)+i,hi=lo+n+1;
    indices.push(lo,hi,lo+1,lo+1,hi,hi+1);
  }
  if(cap)k.sheet(b,mat,rings.at(-1).slice(0,-1).reverse());
  const geo=new BufferGeometry();
  // Omitted face panels can leave unused vertices in the slit. Export only
  // drawn vertices so every normal has at least one contributing face.
  const used=[...new Set(indices)],map=new Map(used.map((v,i)=>[v,i]));
  geo.setAttribute('position',new Float32BufferAttribute(used.flatMap(v=>positions.slice(3*v,3*v+3)),3));
  geo.setAttribute('uv',new Float32BufferAttribute(used.flatMap(v=>uv.slice(2*v,2*v+2)),2));
  geo.setIndex(indices.map(v=>map.get(v)));geo.computeVertexNormals();
  k.add(b,mat,geo);
}

// A deliberately open sleeve follows the joint axis. Three short neighbouring
// courses can articulate over one another without covering the back of the hand.
export function cuff(k,b,mat,start,end,from,to,r0,r1,facets=10) {
  const a=new Vector3(...mix(start,end,from)), c=new Vector3(...mix(start,end,to));
  const axis=c.clone().sub(a).normalize();
  const u=axis.clone().cross(Math.abs(axis.z)>.85?new Vector3(1,0,0):new Vector3(0,0,1)).normalize();
  const v=axis.clone().cross(u).normalize();
  const pts=[],uv=[],ix=[];
  for(const [j,o,r] of [[0,a,r0],[1,c,r1]])for(let i=0;i<=facets;i++){
    const t=tau*i/facets;
    pts.push(...o.clone().addScaledVector(u,r*Math.cos(t)).addScaledVector(v,r*Math.sin(t)).toArray());
    uv.push(i/facets,j);
  }
  for(let i=0;i<facets;i++){const up=i+facets+1;ix.push(i,i+1,up,up,i+1,up+1);}
  const geo=new BufferGeometry();
  geo.setAttribute('position',new Float32BufferAttribute(pts,3));geo.setAttribute('uv',new Float32BufferAttribute(uv,2));
  geo.setIndex(ix);geo.computeVertexNormals();k.add(b,mat,geo);
}

export function pipe(k,b,m,points,r,widthAtEnd=r,n=5) {
  for(let i=1;i<points.length;i++) {
    const t0=(i-1)/(points.length-1),t=i/(points.length-1);
    k.rod(b,m,points[i-1],points[i],r+(widthAtEnd-r)*t0,r+(widthAtEnd-r)*t,n);
  }
}

export function plaque(k,b,m,c,w,h,shape='shield',depth=.009) {
  const shapes={
    shield:[[-.5,.49],[.50,.49],[.48,-.13],[.0,-.56],[-.46,-.19]],
    lance:[[0,.64],[.48,.09],[.33,-.26],[0,-.58],[-.28,-.29],[-.48,.1]],
    arch:[[-.46,-.5],[.46,-.5],[.46,.11],[.27,.37],[0,.58],[-.29,.35],[-.46,.10]],
    page:[[-.51,.49],[-.13,.43],[0,.36],[.20,.45],[.51,.51],[.50,-.39],[.16,-.43],[0,-.52],[-.19,-.45],[-.5,-.42]],
    belt:[[-.5,.42],[.45,.5],[.5,-.32],[-.44,-.5]]
  };
  const contour=shapes[shape],front=contour.map(([x,y])=>[c[0]+x*w,c[1]+y*h,c[2]-depth*.5]);
  const rear=front.map(([x,y,z])=>[x,y,z+depth]);
  k.sheet(b,m,front);k.sheet(b,m,[...rear].reverse());
  for(let i=0;i<front.length;i++){const n=(i+1)%front.length;k.sheet(b,m,[front[i],rear[i],rear[n],front[n]]);}
}

export function arch(k,b,m,c,w,h,r=.006) {
  const pos=(x,y)=>[c[0]+w*x,c[1]+h*y,c[2]];
  for(const s of sides)
    pipe(k,b,m,[pos(s*.5,0),pos(s*.5,.48),pos(s*.32,.77),pos(0,1)],r,r*.78,5);
}
export function ornament(k,b,mat,c,kind,size){
  const [x,y,z]=c, pt=([u,v])=>[x+u*size,y+v*size,z];
  const paths={
    flame:[[[-.38,-.25],[-.19,.08],[.16,.55],[.1,.18],[.40,-.08],[.25,-.39],[-.13,-.47],[-.38,-.25]]],
    page:[[[-.45,.34],[-.07,.23],[0,.15],[.43,.33],[.40,-.27],[0,-.41],[-.4,-.29],[-.45,.34]],[[0,.15],[0,-.38]]],
    moth:[[[0,-.24],[-.42,-.10],[-.26,.06],[-.49,.46],[0,.12],[.49,.46],[.26,.04],[.41,-.12],[0,-.24]],[[0,.28],[0,-.40]]],
    bell:[[[-.45,-.32],[-.28,-.14],[-.22,.22],[0,.41],[.22,.22],[.28,-.15],[.45,-.32],[-.45,-.32]]],
    tear:[[[0,.56],[.32,.02],[.35,-.23],[.14,-.40],[-.14,-.40],[-.34,-.23],[-.29,.08],[0,.56]]],
    vial:[[[-.14,.5],[.14,.5],[.14,.11],[.36,-.15],[.27,-.40],[-.28,-.40],[-.35,-.15],[-.14,.11],[-.14,.5]]],
    moon:[[[.30,.42],[-.02,.30],[-.14,.06],[-.08,-.21],[.28,-.34],[-.11,-.39],[-.4,-.12],[-.38,.20],[-.10,.43],[.30,.42]]],
    stitch:[[[-.34,-.35],[.34,.40]],[[-.34,-.09],[-.03,-.28]],[[-.11,.13],[.15,-.04]],[[.10,.35],[.34,.18]]],
    quill:[[[-.38,-.42],[.33,.45],[.31,.10],[.04,-.19],[-.24,-.24]],[[-.1,-.06],[-.14,.17],[.33,.45]]],
    reed:[[[-.27,-.43],[-.26,.36]],[[0,-.40],[.02,.53]],[[.24,-.42],[.29,.25]]],
    key:[[[0,-.44],[0,.14],[.23,.25],[.16,.43],[-.16,.43],[-.23,.25],[0,.14]],[[0,-.28],[.21,-.28],[.21,-.39]]],
    wheel:[[[-.35,0],[0,.35],[.35,0],[0,-.35],[-.35,0]],[[-.24,-.22],[.24,.22]],[[-.24,.22],[.24,-.22]]],
    fork:[[[0,-.48],[0,-.06],[-.28,.14],[-.32,.45]],[[0,-.06],[.27,.13],[.3,.45]]],
    eye:[[[-.49,0],[-.24,.23],[.04,.27],[.49,0],[.18,-.23],[-.18,-.21],[-.49,0]],[[0,.20],[0,-.18]]],
    coin:[[[-.33,.19],[0,.38],[.32,.18],[.32,-.18],[0,-.36],[-.32,-.18],[-.33,.19]],[[0,.21],[0,-.20]]],
    thorn:[[[-.27,-.45],[.28,.45]],[[-.15,-.24],[-.38,-.03]],[[.11,.16],[.37,.21]]],
    arch:[[[-.38,-.4],[-.38,.11],[0,.49],[.38,.11],[.38,-.4]],[[-.19,-.4],[-.19,.0],[0,.22],[.19,.0],[.19,-.4]]],
    smoke:[[[-.19,-.4],[.10,-.16],[-.12,.04],[.10,.26],[-.01,.47]]],
    spindle:[[[0,-.48],[0,.50]],[[-.24,-.05],[.04,.24],[.24,-.07],[-.24,-.05]]],
    horn:[[[-.35,.40],[-.36,.03],[-.14,-.31],[.18,-.39],[.39,-.15],[.07,-.22],[-.12,-.09],[-.35,.40]]],
    scarab:[[[-.30,.23],[0,.42],[.31,.23],[.38,-.16],[0,-.43],[-.36,-.14],[-.30,.23]],[[0,.25],[0,-.32]]],
  };
  for(const path of paths[kind])pipe(k,b,mat,path.map(pt),size*.038,size*.038,4);
}
