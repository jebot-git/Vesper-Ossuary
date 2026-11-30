"""Small donor-inspired fittings on existing, fully functional equipment rigs.

All positions are authoring-space Blender metres. Geometry is additive and
uses existing rigid joints; original contacts and skin are not replaced.
"""
from .kit import Kit

def cord(k,points,radius,material):
    for a,b in zip(points,points[1:]):k.limb(a,b,radius,radius,material,5)

def sainted_sabre(k,pivots):
    # Paired narrow rays echo the donor's reliquary basket while remaining at
    # the guard, above the grip and behind the blade's striking surface.
    k.use('Grip')
    # The original quillons slope in both depth and height. These are the
    # midpoints of the front facet at its two measured end caps in bind space.
    left=(-.10768,.09609,.11353)
    right=(.07433,.08080,.09771)
    def inset(x,lift):
        t=(x-left[0])/(right[0]-left[0])
        return (x,left[1]+t*(right[1]-left[1])-.97*lift,
                left[2]+t*(right[2]-left[2])+.24*lift)
    for side in (-1,1):
        center=inset(side*.043,.005)
        cord(k,[inset(side*.025,-.001),center,inset(side*.064,-.001)],.0032,'brass')
        k.ell(center,(.0045,.0035,.0045),'blood',6,3)


def condemned_visage(k,pivots):
    # Four rivets frame the moving porcelain face; the cylinder and loading
    # socket are untouched and remain governed by the original animation.
    k.use('PorcelainMask');z=pivots['PorcelainMask'][2]
    # The two mask cheeks have different normals. Seat each 4 mm stud
    # 1 mm outside its original cheek facet and bury the shank in the mask.
    for xx,yy in [(-.017024,.100876),(.016493,.102)]:
        for dz in (-.014,.014):
            k.ell((xx,yy,z+dz),(.004,.003,.004),'brass',6,3)

def candle_novice_body(k,pivots):
    # On the two existing torso pouches, add the donor's fine edging without
    # changing the pocket openings or inventory hit targets.
    k.use('Chest')
    for side in (-1,1):
        x=side*.112
        # Follow the pocket face, stepping out only onto the thicker flap.
        points=[(x-.035,.184,1.001),(x-.035,.184,1.042),(x-.035,.191,1.051),
                (x-.035,.191,1.062),(x+.035,.191,1.062),(x+.035,.191,1.051),
                (x+.035,.184,1.042),(x+.035,.184,1.001)]
        cord(k,points,.0025,'brass')

RECIPES={'sainted_sabre':sainted_sabre,'condemned_visage':condemned_visage,
         'candle_novice__body':candle_novice_body}
def build(slug,pivots):
    k=Kit()
    for joint,point in pivots.items():k.part(joint,point)
    RECIPES[slug](k,pivots)
    return k
