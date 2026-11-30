"""Mesh construction in Blender metres. Keep UV seams per face corner."""
from math import cos, sin, pi, tau, sqrt

def cross(a,b):
    return (a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0])

def unit(v):
    length=sqrt(sum(x*x for x in v))
    if length<1e-9:
        raise ValueError('Coincident primitive endpoints')
    return tuple(x/length for x in v)

def planar(points):
    """Drop the dominant normal axis. Preserve aspect ratio on the texture tile."""
    normal=[0.,0.,0.]
    for a,b in zip(points,points[1:]+points[:1]):
        for i,v in enumerate(cross(a,b)):
            normal[i]+=v
    axes=[0,1,2]
    axes.remove(max(axes,key=lambda i:abs(normal[i])))
    x,y=axes
    lo=[min(v[i] for v in points) for i in axes]
    hi=[max(v[i] for v in points) for i in axes]
    span=max(hi[0]-lo[0],hi[1]-lo[1],1e-12)
    return [(.5+(p[x]-(hi[0]+lo[0])/2)/span,.5+(p[y]-(hi[1]+lo[1])/2)/span) for p in points]

class Kit:
    def __init__(self):
        self.verts=[]
        self.faces=[]
        self.materials=[]
        self.uv=[]
        self.weights=[]
        self.vertex_tints={}
        self.parts={}
        self.current=None
        self.motion={}

    def part(self,name,pivot,parent=None):
        if parent is not None and parent not in self.parts:
            raise ValueError(f'Unknown parent {parent}')
        self.parts[name]=(tuple(pivot),parent)
        self.use(name)

    def use(self,name):
        if name not in self.parts:
            raise KeyError(name)
        self.current=name

    def add(self,vertices,faces,mat,uv=None):
        offset=len(self.verts)
        self.verts.extend(vertices)
        self.weights.extend([self.current]*len(vertices))
        for i,face in enumerate(faces):
            self.faces.append(tuple(offset+j for j in face))
            self.materials.append(mat)
            self.uv.append(uv[i] if uv is not None else planar([vertices[j] for j in face]))

    def box(self,center,size,mat):
        x,y,z=center
        a,b,c=(v*.5 for v in size)
        vertices=[(x+sx*a,y+sy*b,z+sz*c) for sz in (-1,1) for sy in (-1,1) for sx in (-1,1)]
        self.add(vertices,[(0,2,3,1),(4,5,7,6),(0,1,5,4),(2,6,7,3),(0,4,6,2),(1,3,7,5)],mat)

    def plate(self,points_xz,y,depth,mat):
        p=list(points_xz)
        if p[0]==p[-1]:
            p.pop()
        if sum(a[0]*b[1]-b[0]*a[1] for a,b in zip(p,p[1:]+p[:1]))<0:
            p.reverse()
        n=len(p)
        verts=[(x,h,z) for h in (y,y+depth) for x,z in p]
        faces=[tuple(range(n)),tuple(reversed(range(n,2*n)))]
        faces.extend(((i+1)%n,i,i+n,(i+1)%n+n) for i in range(n))
        self.add(verts,faces,mat)

    def limb(self,a,b,r1,r2,mat,sides=7):
        axis=unit(tuple(y-x for x,y in zip(a,b)))
        u=unit(cross(axis,(0,0,1) if abs(axis[2])<.9 else (0,1,0)))
        v=cross(axis,u)
        verts=[]
        rings=[]
        for p,r in [(a,r1),(b,r2)]:
            ids=[]
            for i in range(sides if r>1e-8 else 1):
                ids.append(len(verts))
                t=tau*i/sides
                verts.append(tuple(p[j]+r*(cos(t)*u[j]+sin(t)*v[j]) for j in range(3)))
            rings.append(ids)
        lower,upper=rings
        faces=[]
        uv=[]
        for ring in [lower[::-1],upper]:
            if len(ring)>2:
                faces.append(ring)
                uv.append(planar([verts[i] for i in ring]))
        for i in range(sides):
            j=(i+1)%sides
            face=[lower[i%len(lower)],lower[j%len(lower)],upper[j%len(upper)],upper[i%len(upper)]]
            coords=[(i/sides,0),( (i+1)/sides,0),((i+1)/sides,1),(i/sides,1)]
            keep=[k for k in range(4) if face[k]!=face[k-1]]
            faces.append([face[k] for k in keep])
            uv.append([coords[k] for k in keep])
        self.add(verts,faces,mat,uv)

    def ell(self,center,radii,mat,sides=8,rings=5):
        vertices=[]
        longitude=[]
        for j in range(rings+1):
            phi=pi*j/rings-pi/2
            row=[]
            for i in range(1 if j in (0,rings) else sides):
                t=tau*i/sides
                row.append(len(vertices))
                vertices.append(tuple(c+r*d for c,r,d in zip(center,radii,(cos(phi)*cos(t),cos(phi)*sin(t),sin(phi)))))
            longitude.append(row)
        faces=[]
        uv=[]
        for j,(a,b) in enumerate(zip(longitude,longitude[1:])):
            for i in range(sides):
                face=[a[i%len(a)],a[(i+1)%len(a)],b[(i+1)%len(b)],b[i%len(b)]]
                coords=[(i/sides,j/rings),((i+1)/sides,j/rings),((i+1)/sides,(j+1)/rings),(i/sides,(j+1)/rings)]
                keep=[k for k in range(4) if face[k]!=face[k-1]]
                faces.append([face[k] for k in keep])
                uv.append([coords[k] for k in keep])
        self.add(vertices,faces,mat,uv)

    def torus(self,center,major,minor,mat,sides=12,rings=5):
        vertices=[]
        faces=[]
        uv=[]
        for i in range(sides):
            a=tau*i/sides
            for j in range(rings):
                b=tau*j/rings
                r=major+minor*cos(b)
                vertices.append((center[0]+r*cos(a),center[1]+minor*sin(b),center[2]+r*sin(a)))
                idx=lambda h,k:(h%sides)*rings+k%rings
                corners=[(i,j),(i,j+1),(i+1,j+1),(i+1,j)]
                faces.append([idx(h,k) for h,k in corners])
                uv.append([(h/sides,k/rings) for h,k in corners])
        self.add(vertices,faces,mat,uv)
