"""Joint-bound fittings drawn from the paid denizen concepts, in Blender metres."""
from math import sin, cos, pi, tau
import numpy as np
from .kit import Kit


def cord(k, points, radius, material):
    for start, end in zip(points, points[1:]):
        k.limb(start, end, radius, radius, material, 5)


def window_moth(k, pivots):
    # Pointed lead cames subdivide the donor's high green panes. Each network
    # belongs to one wing only, including the tear-shaped jewel on each tail.
    windows = [
        [(0.35,1.16),(0.39,1.27),(0.45,1.33),(0.50,1.31),(0.55,1.24)],
        [(0.50,1.31),(0.53,1.39),(0.59,1.43),(0.64,1.39),(0.67,1.32)],
        [(0.60,1.43),(0.67,1.47),(0.72,1.46),(0.75,1.42)],
    ]
    for side, label in [(-1,"L"),(1,"R")]:
        k.use("forewing."+label)
        for arch in windows:
            cord(k, [(side*x,-.086,z) for x,z in arch], .008, "brass")
        k.use("hindwing."+label)
        jewel = [(.44,.778),(.401,.85),(.419,.889),(.453,.903),(.484,.866),(.48,.841)]
        pts = [(side*x,-.031,z) for x,z in jewel]
        k.add([*pts,(side*.445,-.060,.853)],
              [(i,(i+1)%len(pts),len(pts)) if side<0 else (len(pts),(i+1)%len(pts),i)
               for i in range(len(pts))],"glass")
        cord(k,pts+[pts[0]],.006,"brass")


def font_hydra(k, pivots):
    # Relief sits against the tapered bowl, above the flared stone base.
    k.use("body")
    for i in range(9):
        theta = pi + (i+.5)*tau/9
        def surface(angle,z):
            # Radius to the flat face of the nine-sided bowl.
            r = (.21+.17*((z+.018-.18)/.35))*cos(pi/9)/cos(angle-theta)+.009
            return (r*cos(angle),r*sin(angle),z)
        arch = [(-.22,.316),(-.22,.368),(-.17,.401),(-.09,.422),
                (0,.452),(.09,.422),(.17,.401),(.22,.368),(.22,.316)]
        cord(k,[surface(theta+a,z) for a,z in arch],.016,"ceramic")
        foot = surface(theta,.398)
        k.ell(foot,(.018,.018,.028),"stone",6,3)


def bridle_hound(k, pivots):
    # Fit the embroidered shoulder cloth to the original trunk stations, on
    # the intact flank. The open throat and all foreleg joints remain clear.
    k.use("body")
    ys = [-.43,-.31,-.18,-.02,.12,.22]
    centers = [.84,.81,.80,.805,.84,.86]
    widths = [.188,.245,.260,.236,.172,.143]
    heights = [.273,.342,.355,.301,.207,.145]
    def surface(y,angle,lift):
        z,rx,rz = (np.interp(y,ys,series) for series in (centers,widths,heights))
        return ((rx+lift)*sin(angle), y, z+(rz+lift)*cos(angle))
    stations = [-.27,-.18,-.02,.12,.19]
    angles = [.03,.42,.83,1.22,1.61]
    cloth = [surface(y,a,.012) for y in stations for a in angles]
    n=len(angles)
    k.add(cloth,[(j,j+1,j+1+n,j+n) for row in range(len(stations)-1)
                 for j in range(row*n,(row+1)*n-1)],"velvet")
    cord(k,[surface(y,1.61,.020) for y in stations],.009,"brass")
    cord(k,[surface(stations[0],a,.019) for a in angles],.008,"leather")
    # A broad processional cross survives at dungeon viewing distance.
    for y0,y1,a0,a1 in [(-.038,-.005,.26,1.48),(-.105,.068,.65,.80)]:
        a=[a0,(a0+a1)/2,a1]
        k.add([surface(y,angle,.025) for y in (y0,y1) for angle in a],
              [(0,1,4,3),(1,2,5,4)],"brass")


def wax_arbitrator(k,pivots):
    k.use("Head")
    x0,y0,z0=pivots["Head"]
    # Deep red seals interrupt the dark blindfold on the donor's wax mask.
    for side in (-1,1):
        x=x0+side*.072
        k.ell((x,y0-.150,z0+.119),(.055,.023,.059),"brass",9,4)
        k.ell((x,y0-.168,z0+.119),(.043,.017,.047),"blood",9,4)
        k.limb((x,y0-.185,z0+.138),(x+side*.014,y0-.185,z0+.108),.005,.005,"wax",5)
        # Short torn veil tails hang clear of the shoulder throughout the tell.
        points=[(x0+side*.110,y0-.058,z0+.091),(x0+side*.171,y0-.008,z0+.051),
                (x0+side*.209,y0+.001,z0-.115),(x0+side*.183,y0-.016,z0-.093),
                (x0+side*.170,y0-.014,z0-.151),(x0+side*.132,y0-.046,z0-.058)]
        k.add(points,[tuple(range(6)) if side<0 else tuple(reversed(range(6)))],"parchment")


RECIPES = {fn.__name__: fn for fn in (window_moth,font_hydra,bridle_hound,wax_arbitrator)}


def build(slug, pivots):
    k=Kit()
    for joint, point in pivots.items():
        k.part(joint,point)
    RECIPES[slug](k,pivots)
    return k
