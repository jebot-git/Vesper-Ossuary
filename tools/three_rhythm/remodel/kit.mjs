// Components and bind pivots use the same absolute metre coordinates. Each
// component becomes part of one indexed, rigid-weighted skin at export.
import * as T from 'three';
import { tiles } from './surfaces.mjs';

const V = p => new T.Vector3(...p);
export class Kit {
  constructor(tints,materials=tiles) {
    this.tints=tints; this.materials=materials; this.parts=new Map(); this.pieces=[];
    this.joint('root',null,0,0,0,'root');
  }
  joint(name,parent,x,y,z,role) {
    if(this.parts.has(name)||parent&&!this.parts.has(parent))throw Error('Invalid joint '+name+' on '+parent);
    const world=new T.Vector3(x,y,z),bone=new T.Bone();
    bone.name=name;
    bone.position.copy(world);
    if(parent){
      const p=this.parts.get(parent);
      bone.position.sub(p.world);p.bone.add(bone);
    }
    this.parts.set(name,{bone,world,role,index:this.parts.size});
    return name;
  }
  add(b,m,g) {
    if(!this.parts.has(b)||!this.materials.includes(m))throw Error('Unknown joint or finish '+b+' / '+m);
    this.pieces.push({b,m,g});
  }
  ell(b,m,p,r,rot=[0,0,0]) {
    const g=new T.SphereGeometry(1,8,5);
    g.scale(...r).applyMatrix4(new T.Matrix4().makeRotationFromEuler(new T.Euler(...rot))).translate(...p);
    this.add(b,m,g);
  }
  rod(b,m,start,end,r1,r2,segments=7){
    const a=V(start),d=V(end).sub(a),h=d.length();
    if(h<1e-7)throw Error('Zero-length rod on '+b);
    const g=new T.CylinderGeometry(r2,r1,h,segments,1);
    g.applyQuaternion(new T.Quaternion().setFromUnitVectors(new T.Vector3(0,1,0),d.normalize()));
    g.translate(...a.add(V(end)).multiplyScalar(.5).toArray());this.add(b,m,g);
  }
  ring(b,m,p,r,t,rot=[0,0,0]){
    const g=new T.TorusGeometry(r[0],t,5,14);
    g.scale(1,r[1]/r[0],1).applyMatrix4(new T.Matrix4().makeRotationFromEuler(new T.Euler(...rot))).translate(...p);this.add(b,m,g);
  }
  sheet(b,m,points){
    const pts=points.map(V),normal=new T.Vector3();
    for(let i=0;i<pts.length;i++)normal.add(new T.Vector3().crossVectors(pts[i],pts[(i+1)%pts.length]));
    const axis=normal.toArray().map(Math.abs),drop=axis.indexOf(Math.max(...axis));
    const uv=pts.map(p=>new T.Vector2(...p.toArray().filter((_,i)=>i!==drop)));
    const bounds=new T.Box2().setFromPoints(uv),size=bounds.getSize(new T.Vector2());
    const faces=T.ShapeUtils.triangulateShape(uv,[]);
    for(const face of faces){
      const [a,b,c]=face.map(i=>pts[i]);
      if(b.clone().sub(a).cross(c.clone().sub(a)).dot(normal)<0)face.reverse();
    }
    const g=new T.BufferGeometry();
    g.setAttribute('position',new T.Float32BufferAttribute(points.flat(),3));
    g.setAttribute('uv',new T.Float32BufferAttribute(uv.flatMap(v=>v.sub(bounds.min).divide(size).toArray()),2));
    g.setIndex(faces.flat());g.computeVertexNormals();this.add(b,m,g);
  }
  mesh(targetHeight,floorY=0){
    const geo=new T.BufferGeometry(),p=[],normal=[],uv=[],color=[],joints=[],weights=[],ix=[];
    for(const {b,m,g} of this.pieces){
      const at=g.attributes,base=p.length/3,tile=this.materials.indexOf(m),joint=this.parts.get(b).index;
      for(let i=0;i<at.position.count;i++){
        const v=new T.Vector3().fromBufferAttribute(at.position,i);
        p.push(...v.toArray());normal.push(at.normal.getX(i),at.normal.getY(i),at.normal.getZ(i));
        uv.push(((tile%4)*128+8+112*at.uv.getX(i))/512,((tile>>2)*128+8+112*at.uv.getY(i))/512);
        color.push(...(this.tints[m]??[1,1,1]));joints.push(joint,0,0,0);weights.push(1,0,0,0);
      }
      const items=g.index.array;
      for(let i=0;i<items.length;i+=3){
        const a=new T.Vector3().fromBufferAttribute(at.position,items[i]);
        const d=new T.Vector3().fromBufferAttribute(at.position,items[i+1]).sub(a);
        const e=new T.Vector3().fromBufferAttribute(at.position,items[i+2]).sub(a);
        if(d.cross(e).lengthSq()>1e-20)ix.push(base+items[i],base+items[i+1],base+items[i+2]);
      }
    }
    geo.setAttribute('position',new T.Float32BufferAttribute(p,3));
    geo.computeBoundingBox();
    const bounds=geo.boundingBox,scale=targetHeight===undefined?1:targetHeight/(bounds.max.y-bounds.min.y);
    const lift=targetHeight===undefined?0:floorY-bounds.min.y*scale;
    geo.scale(scale,scale,scale).translate(0,lift,0);
    for(const part of this.parts.values()){part.bone.position.multiplyScalar(scale);part.world.multiplyScalar(scale);}
    // Move every first-level pivot together and keep the motion root at floor zero.
    for(const part of this.parts.values()){
      if(part.bone.parent===this.parts.get('root').bone)part.bone.position.y+=lift;
      if(part.role!=='root')part.world.y+=lift;
    }
    geo.setAttribute('normal',new T.Float32BufferAttribute(normal,3));
    geo.setAttribute('uv',new T.Float32BufferAttribute(uv,2));
    geo.setAttribute('color',new T.Float32BufferAttribute(color,3));
    geo.setAttribute('skinIndex',new T.Uint16BufferAttribute(joints,4));
    geo.setAttribute('skinWeight',new T.Float32BufferAttribute(weights,4));
    geo.setIndex(ix);geo.computeBoundingBox();
    const mat=new T.MeshStandardMaterial({vertexColors:true,roughness:1,metalness:1,side:T.DoubleSide});
    mat.name='Infirmary atlas';
    const mesh=new T.SkinnedMesh(geo,mat);
    mesh.name='WardSkin';mesh.add(this.parts.get('root').bone);mesh.updateMatrixWorld(true);
    mesh.bind(new T.Skeleton(Array.from(this.parts.values(),p=>p.bone)));
    return mesh;
  }
}
