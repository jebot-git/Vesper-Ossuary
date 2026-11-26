"""First-person chapel armory. Dimensions are metres in each grip's local frame."""
from math import cos, pi, radians, sin
from .kit import Kit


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
        self.kit.plate(points,y,depth,material)

    def gem(self, x, z, radius=.035, material="glass", y=-.029):
        self.kit.ell((x,y,z),(radius,.65*radius,1.20*radius),
                     material,sides=7,rings=3)

    def ring(self, x, z, radius, tube, material, y=0):
        self.kit.torus((x,y,z),radius,tube,material)

    def grip(self, top=.13, bottom=-.12, material="wood", width=.022):
        self.rod((0,0,bottom),(0,0,top),width,material,tip=width*.91,sides=8)
        self.rod((0,0,-.088),(0,0,.075),width*1.16,"hide",sides=8)
        for z in (-.09,.074):
            self.rod((0,0,z-.008),(0,0,z+.008),width*1.29,"brass",sides=8)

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


from . import melee, ranged

MELEE = {make.__name__: name for name,make in melee.RECIPES}
RANGED = {make.__name__: name for name,make in ranged.RECIPES}
ROSTER = {**MELEE, **RANGED}
_RECIPES = {make.__name__: make for _,make in melee.RECIPES + ranged.RECIPES}


def build(asset_id):
    kit=Kit()
    kit.part("Grip",(0,0,0))
    kit.weapon_motion={}
    kit.ranged=asset_id in RANGED
    pitch=_RECIPES[asset_id](Bench(kit))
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
