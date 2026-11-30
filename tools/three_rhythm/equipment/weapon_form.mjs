// Absolute model-space primitives, with a blade basis oriented through the
// tracked guard and strike. All public dimensions in the profiles are metres.
import * as T from 'three';

export const add=(a,b)=>a.map((n,i)=>n+b[i]);
export const mix=(a,b,t)=>a.map((n,i)=>n+(b[i]-n)*t);
export const len=(p)=>Math.hypot(...p);
export const mul=(p,n)=>p.map(v=>v*n);

export class Weapon {
  constructor(k,row){
    this.k=k; this.row=row; this.profile=row.profile; this.bone='root';
    const gripAxis=row.profile.supportGrip??row.profile.strikeFace?.center??[0,1,0];
    const radius=Math.hypot(gripAxis[1],gripAxis[2]);
    this.up=[0,gripAxis[1]/radius,gripAxis[2]/radius];
    this.relief=[0,-this.up[2],this.up[1]];
  }
  p(x,y,z=0){return add([x,0,0],add(mul(this.up,y),mul(this.relief,z)));}
  u(p){return p[1]*this.up[1]+p[2]*this.up[2];}
  pivot(b){return this.row.joints[b];}
  on(bone,fn){
    if(!this.k.parts.has(bone))throw Error(this.row.id+' missing '+bone);
    const prev=this.bone;this.bone=bone;fn(this.pivot(bone));this.bone=prev;
  }
  rod(a,b,r,t=r,mat='brass',n=7){if(len(a.map((x,i)=>x-b[i]))>.00001)this.k.rod(this.bone,mat,a,b,r,t,n);}
  ell(c,r,mat='glass',rot){this.k.ell(this.bone,mat,c,r,rot);}
  hoop(c,rx,ry,t,mat='brass',rot=[0,0,0]){this.k.ring(this.bone,mat,c,[rx,ry],t,rot);}
  sheet(pts,m){this.k.sheet(this.bone,m,pts);}
  // Extruded silhouette with a coloured bevel and a carved shallow ridge.
  panel(pts,normal,mat,edge='brass'){
    const c=pts.reduce((a,p)=>add(a,mul(p,1/pts.length)),[0,0,0]);
    const pa=pts.map(p=>add(p,mul(normal,-.55)));
    const pb=pts.map(p=>add(mix(p,c,.035),normal));
    this.sheet(pa.slice().reverse(),edge);this.sheet(pb,mat);
    for(let i=0;i<pts.length;i++){
      const j=(i+1)%pts.length;this.sheet([pa[i],pa[j],pb[j],pb[i]],edge);
    }
  }
  plate(coords,depth,mat,edge='brass'){
    this.panel(coords.map(([x,y,z=0])=>this.p(x,y,z)),mul(this.relief,depth),mat,edge);
  }
  // The fuller is a continuous ridge rather than paint. A pointed section
  // can be biased sideways to build crescent, quill or downturned profiles.
  blade(stations,mat='iron',ridge='brass',thick=.010){
    const rings=stations.map(([x,y,width,depth=0])=>[
      this.p(x-width,y,depth),this.p(x-width*.22,y,depth+thick),
      this.p(x+width,y,depth),this.p(x-width*.22,y,depth-thick)
    ]);
    for(let j=1;j<rings.length;j++)for(let i=0;i<4;i++){
      const q=(i+1)%4;this.sheet([rings[j-1][i],rings[j-1][q],rings[j][q],rings[j][i]],
        i===0?ridge:mat);
    }
    this.sheet(rings[0].slice().reverse(),ridge);this.sheet(rings.at(-1),mat);
  }
  // A sectioned elliptical sleeve is inexpensive enough to leave the mesh
  // budget for openwork, working parts, and the playable silhouette.
  sleeve(a,b,sections,mat,n=9){
    const axis=new T.Vector3(...b).sub(new T.Vector3(...a)).normalize();
    const x=Math.abs(axis.x)<.90?new T.Vector3(1,0,0):new T.Vector3(0,1,0);
    x.addScaledVector(axis,-axis.dot(x)).normalize();
    const v=new T.Vector3().crossVectors(axis,x);
    const loops=sections.map(([t,rx,ry])=>Array.from({length:n},(_,j)=>{
      const angle=j*Math.PI*2/n;const p=new T.Vector3(...mix(a,b,t));
      return p.addScaledVector(x,Math.cos(angle)*rx).addScaledVector(v,Math.sin(angle)*(ry??rx)).toArray();
    }));
    this.sheet(loops[0].slice().reverse(),mat);this.sheet(loops.at(-1),mat);
    for(let i=1;i<loops.length;i++)for(let j=0;j<n;j++){
      const q=(j+1)%n;this.sheet([loops[i-1][j],loops[i-1][q],loops[i][q],loops[i][j]],mat);
    }
  }
  wrap(a,b){
    this.sleeve(a,b,[[0,.019,.016],[.14,.021,.018],[.48,.025,.020],[.85,.021,.018],[1,.019,.016]],'leather',8);
    for(const t of [.04,.25,.50,.75,.94])this.rod(mix(a,b,t-.02),mix(a,b,t+.02),.023,.022,
      t===.04||t===.94?'brass':'cloth',8);
  }
}
