// Ward modelling tools. All coordinates used by a socket are relative to its
// bind pivot. Loft sections ascend in Y and wind from the front around +X.
const added = (a, b) => a.map((n, i) => n + b[i]);

export class Figure {
  constructor(kit, scale = 1) {
    this.k = kit;
    this.scale = scale;
  }

  point(p) { return p.map(n => n * this.scale); }

  joint(name, parent, at, role) {
    this.k.joint(name, parent, ...this.point(at), role);
    return new Socket(this, name, at);
  }
}

class Socket {
  constructor(figure, name, origin) {
    this.f = figure;
    this.name = name;
    this.o = origin;
  }

  local(offset) { return added(this.o, offset); }
  world(offset) { return this.f.point(this.local(offset)); }
  sub(offset) { return new Socket(this.f, this.name, this.local(offset)); }
  joint(name, offset, role) { return this.f.joint(name, this.name, this.local(offset), role); }

  ell(mat, p, radii, rotation) {
    this.f.k.ell(this.name, mat, this.world(p), this.f.point(radii), rotation);
  }

  rod(mat, a, b, r, end = r, n = 7) {
    this.f.k.rod(this.name, mat, this.world(a), this.world(b), r*this.f.scale, end*this.f.scale, n);
  }

  ring(mat, p, rx, ry, r, rotation) {
    this.f.k.ring(this.name, mat, this.world(p), this.f.point([rx, ry]), r*this.f.scale, rotation);
  }

  sheet(mat, points) {
    this.f.k.sheet(this.name, mat, points.map(p => this.world(p)));
  }

  // Heights, X radii, Z radii and optional Z centre. An offset between
  // sections gives the cowl and cassock their forward-slumped contours.
  loft(mat, rows, n = 10) {
    const loops = rows.map(([y, rx, rz, z = 0]) => Array.from({length:n}, (_, i) => {
      const a = i*2*Math.PI/n;
      return [rx*Math.sin(a),y,z+rz*Math.cos(a)];
    }));
    for (let j=0; j<loops.length-1; ++j) {
      for (let i=0; i<n; ++i) {
        const q=(i+1)%n;
        this.sheet(mat,[loops[j][i],loops[j][q],loops[j+1][q],loops[j+1][i]]);
      }
    }
    this.sheet(mat,loops[0].slice().reverse());
    this.sheet(mat,loops.at(-1));
  }

  // Extrude an XY silhouette. Reverse clockwise contours for consistent caps.
  plate(mat, outline, z, thick) {
    const points=outline.slice();
    const area=points.reduce((sum,[x,y],i) => {
      const [nx,ny]=points[(i+1)%points.length];
      return sum+x*ny-y*nx;
    },0);
    if(area<0) points.reverse();
    const front=points.map(([x,y])=>[x,y,z+thick/2]);
    const rear=points.map(([x,y])=>[x,y,z-thick/2]);
    this.sheet(mat,front);
    this.sheet(mat,rear.slice().reverse());
    for (let i=0; i<points.length; ++i) {
      const q=(i+1)%points.length;
      this.sheet(mat,[front[i],rear[i],rear[q],front[q]]);
    }
  }

  // Tracery follows a pointed two-centre arch. The ring of smaller
  // arches around a shrine shares its column feet with the large vault.
  arch(width, height, radius, angle = 0) {
    const along = (u,y,z=0) => [u*Math.cos(angle)-z*Math.sin(angle),y,
      u*Math.sin(angle)+z*Math.cos(angle)];
    for(const side of sides){
      const knots=[[1,0],[1,.47],[.88,.67],[.53,.84],[0,1]];
      for(let i=1;i<knots.length;i++){
        const pt = ([x,y]) => along(side*width*.5*x,height*y);
        this.rod('brass',pt(knots[i-1]),pt(knots[i]),radius,radius*.91,6);
      }
      this.rod('brass',along(side*width*.5,-.017),along(side*width*.5,.035),radius*1.75,radius*1.3);
    }
  }

  finial(height, r) {
    this.rod('brass',[0,0,0],[0,height*.46,0],r*.86,r*.43);
    this.ell('brass',[0,height*.46,0],[r*.88,r*.83,r*.88]);
    this.rod('brass',[0,height*.50,0],[0,height,0],r*.62,.001,6);
  }

  // A slit pupil in a forward-facing limbus.
  lens(p, r, casing='brass') {
    const s=this.sub(p);
    s.ell(casing,[0,0,0],[r*1.14,r,r*.48]);
    s.ell('teal',[0,0,r*.30],[r*.88,r*.77,r*.34]);
    s.ell('ember',[0,0,r*.60],[r*.21,r*.49,r*.11]);
  }

  bell(mat, base, radius, height) {
    const s=this.sub(base);
    s.loft(mat,[[0,radius,radius],[height*.16,radius*.88,radius*.88],
      [height*.67,radius*.47,radius*.47],[height,radius*.23,radius*.23]],8);
    s.ell('ember',[0,-.015,radius*.25],[radius*.25,radius*.35,radius*.27]);
  }
}

export const sides=[-1,1];
export const sideName=s=>s<0?'L':'R';
