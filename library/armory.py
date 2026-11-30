"""First-person chapel armory. Dimensions are metres in each grip's local frame."""
from math import cos, pi, radians, sin
from .kit import Kit, cross, unit


class Bench:
    """Small vocabulary of fittings shared by the chapel's workshops."""

    def __init__(self, kit):
        self.kit = kit

    def moving(self, name, pivot, turn=(0,0,0), travel=(0,0,0)):
        """Weight following fittings to an articulated joint in the recipe's frame."""
        self.kit.part(name,pivot,'Grip')
        self.kit.weapon_motion[name]=(turn,travel)

    def fixed(self):
        self.kit.use('Grip')

    def rod(self, a, b, radius, material, tip=None, sides=7):
        self.kit.limb(a, b, radius, tip if tip is not None else radius,
                      material, sides=sides)

    def rail(self, path, radius, material, y=0, tip=None):
        """Round tracery in the front plane, tapered at the final endpoint."""
        for i, ((x,z),(u,w)) in enumerate(zip(path,path[1:])):
            self.rod((x,y,z),(u,y,w),radius,material,
                     tip if i == len(path)-2 else radius, sides=6)

    def plate(self, points, material, y=-.017, depth=.034):
        # Grind a narrow facet into convex cutting faces. Retain concave
        # silhouettes and thin decorative overlays in their authored plane.
        if not self.kit.ranged and material in ("steel","iron","glass","bone") and depth>=.018:
            turns=[(b[0]-a[0])*(c[1]-b[1])-(b[1]-a[1])*(c[0]-b[0])
                   for a,b,c in zip(points,points[1:]+points[:1],points[2:]+points[:2])]
            if min(turns)>0 or max(turns)<0:
                p=points if turns[0]>0 else points[::-1]
                cx=sum(x for x,_ in p)/len(p)
                cz=sum(z for _,z in p)/len(p)
                verts=[(cx+(x-cx)*scale,level,cz+(z-cz)*scale)
                       for level,scale in ((y,.84),(y+depth*.24,1),(y+depth*.76,1),(y+depth,.84))
                       for x,z in p]
                n=len(p)
                faces=[tuple(range(n)),tuple(reversed(range(3*n,4*n)))]
                for k in range(3):
                    for i in range(n):
                        j=(i+1)%n
                        faces.append((k*n+j,k*n+i,(k+1)*n+i,(k+1)*n+j))
                self.kit.add(verts,faces,material)
                return
        self.kit.plate(points,y,depth,material)

    def gem(self, x, z, radius=.035, material="glass", y=-.029):
        self.kit.ell((x,y,z),(radius,.65*radius,1.20*radius),
                     material,sides=7,rings=3)

    def ring(self, x, z, radius, tube, material, y=0):
        self.kit.torus((x,y,z),radius,tube,material)

    def grip(self, top=.13, bottom=-.12, material="wood", width=.022):
        heel, throat = max(bottom,-.081), min(top,.065)
        if bottom < heel:
            self.rod((0,0,bottom),(0,0,heel),width,material,sides=8)
        if top > throat:
            self.rod((0,0,throat),(0,0,top),width,material,tip=width*.91,sides=8)
        self.wrap((0,0,heel),(0,0,throat),min(.022,max(.018,width)), "hide")

    def wrap(self, a, b, radius, material, trim="brass"):
        """Oval palm swell with lapped leather and two fitted metal ferrules."""
        delta=tuple(end-start for start,end in zip(a,b))
        axis=unit(delta)
        u=unit(cross(axis,(0,0,1) if abs(axis[2])<.9 else (0,1,0)))
        v=cross(axis,u)
        sides=8
        # Intermediate sections lean around the circumference to form the lap.
        sections=[(0,.89,False),(.045,.97,False),(.075,.90,False)]
        for center in (.22,.41,.60,.79):
            sections.extend(((center,.98,True),(center+.032,1.07,True)))
        sections.extend(((.925,.90,False),(.955,.98,False),(1,.89,False)))
        vertices=[]
        for t,profile,lap in sections:
            for j in range(sides):
                angle=2*pi*j/sides
                z=t+(.052*cos(angle) if lap else 0)
                r=radius*profile*(1+.08*sin(pi*t))
                vertices.append(tuple(a[k]+delta[k]*z+r*(u[k]*cos(angle)+.84*v[k]*sin(angle))
                                      for k in range(3)))
        faces=[tuple(reversed(range(sides)))]
        for i in range(len(sections)-1):
            for j in range(sides):
                n=(j+1)%sides
                faces.append((i*sides+j,i*sides+n,(i+1)*sides+n,(i+1)*sides+j))
        faces.append(tuple(range(len(vertices)-sides,len(vertices))))
        first=len(self.kit.faces)
        self.kit.add(vertices,faces,material)
        for i in (0,1,len(sections)-3,len(sections)-2):
            start=first+1+i*sides
            self.kit.materials[start:start+sides]=[trim]*sides

    def eye(self, x,z,rx,rz, material="brass", y=0):
        self.rail([(x-rx,z),(x-rx*.42,z+rz),(x+rx*.42,z+rz),
                   (x+rx,z),(x+rx*.42,z-rz),(x-rx*.42,z-rz),(x-rx,z)],
                  .009,material,y)

    def crescent(self, x,z,r,material="steel",a=-86,b=86,rotation=0):
        """Tapered crescent assembled from closed quadrilateral voussoirs."""
        for i in range(8):
            def points(step):
                t=step/8
                angle=radians(a+(b-a)*t+rotation)
                inner=r*(.974-.32*sin(pi*t))
                return ((x+r*cos(angle),z+r*sin(angle)),
                        (x+inner*cos(angle),z+inner*sin(angle)))
            outer0,inner0=points(i)
            outer1,inner1=points(i+1)
            self.plate([outer0,outer1,inner1,inner0],material,depth=.032)

    def ray(self, x,z,angle,length,width,material, y=-.014):
        a=radians(angle)
        dx,dz=sin(a),cos(a)
        self.plate([(x+width*dz,z-width*dx),(x+dx*length,z+dz*length),
                    (x-width*dz,z+width*dx)],material,y,.028)


from . import melee, ranged, polearms

MELEE = {make.__name__: name for name,make,_,_ in melee.RECIPES}
RANGED = {make.__name__: name for name,make in ranged.RECIPES}
ROSTER = {**MELEE, **RANGED}
_MELEE_RECIPES = {make.__name__: (make,pitch) for _,make,pitch,_ in melee.RECIPES}
_RANGED_RECIPES = {make.__name__: make for _,make in ranged.RECIPES}


def build(asset_id):
    kit=Kit()
    kit.part("Grip",(0,0,0))
    kit.weapon_motion={}
    kit.ranged=asset_id in RANGED
    if kit.ranged:
        pitch=_RANGED_RECIPES[asset_id](Bench(kit))
    elif asset_id in polearms.DESIGNS:
        pitch=polearms.DESIGNS[asset_id][2]
        polearms.build(Bench(kit),asset_id)
    else:
        make,pitch=_MELEE_RECIPES[asset_id]
        make(Bench(kit))
    # Angle the image-side detail toward the player and the tip down the view axis.
    angle=radians(pitch)
    c,s=cos(angle),sin(angle)
    def tilt(v):
        x,y,z=v
        return x,y*c+z*s,z*c-y*s
    kit.verts[:]=[tilt(v) for v in kit.verts]
    kit.parts={name:(tilt(head),parent) for name,(head,parent) in kit.parts.items()}
    kit.weapon_motion={name:(tilt(turn),tilt(travel)) for name,(turn,travel) in kit.weapon_motion.items()}
    return kit
