"""Vertex-painted finishes for selected anatomical surfaces. All distances are metres."""
from math import dist


# Back, flank, belly, and the partially healed patch below one shoulder.
# The dark back breaks the outline against masonry. Fish carry a silver belly,
# while the mammalian flank runs warmer where rubbed by a harness.
PELTS = {
    'processional_hart': ('443742','855651','c5ac91','dfc3a0'),
    'pallbearer_sow': ('464341','70634e','bb907c','d6b0a4'),
    'triptych_lynx': ('40313d','925e45','d2b696','dabc9c'),
    'sacristy_terrapin': ('324b44','69816a','cfb589','b9b392'),
    'hearse_crab': ('3e3548','775054','c29b80','ca917e'),
    'peal_bat': ('473a51','786071','c99792','d1ada3'),
    'pall_crane': ('433f4f','807578','d9cbb0','ba9a93'),
    'chasuble_ray': ('374652','5b8387','cec7ad','c0aaab'),
    'lantern_garpike': ('29434a','567a70','d4cdbc','b2aaa8'),
    'cistern_cantor': ('404b3e','778151','d1bc8b','b4ad8d'),
}

# Outer vestment, faded nap, cool complexion and congested joint.
VESTMENTS = {
    'ink_surgeon': ('27484c','65938a','d8bfa7','846375'),
    'flue_keeper': ('40353d','786b72','bc9f87','856b79'),
    'mortuary_bellows': ('533c45','956c60','cba893','805f73'),
    'choir_twin': ('512a3d','aa6d72','e0c5ab','906777'),
    'night_cartographer': ('343d53','737e99','d6bfab','86718a'),
    'tithe_weight': ('424b55','929995','a9b4ae','777783'),
    'undertow_usher': ('294c4a','79968b','b2c3ad','796c80'),
    'velum_dancer': ('584059','ab8792','e1c8b6','946e85'),
    'scarlet_almoner': ('672f39','b37065','c08981','865768'),
}


def rgb(swatch):
    return tuple(int(swatch[i:i+2],16)/255 for i in (0,2,4))


def mix(a,b,t):
    t=max(0,min(1,t))
    return tuple(x+(y-x)*t for x,y in zip(a,b))


def pelt(kit, first, center, radii):
    colors=PELTS.get(getattr(kit,'species',None))
    if not colors:
        return
    back,flank,belly,scar=map(rgb,colors)
    for i in range(first,len(kit.verts)):
        x,y,z=((v-c)/r for v,c,r in zip(kit.verts[i],center,radii))
        coat=mix(flank,back,z*1.65) if z>=0 else mix(flank,belly,-z*2.0)
        # A diagonal rubbed patch stops below the spine on the left flank.
        ridge=max(0,1-abs(y+.34-.34*z)*4)*max(0,1-abs(z-.18)*2.2)
        kit.vertex_tints[i]=mix(coat,scar,.78*ridge*max(0,min(1,x)))


def cloth(kit, first, colors):
    if not colors:
        return
    dark,fade=map(rgb,colors[:2])
    section=kit.verts[first:]
    bottom=min(p[2] for p in section)
    height=max(p[2] for p in section)-bottom
    width=max(abs(p[0]) for p in section)
    for i,(x,_,z) in enumerate(section,first):
        shoulder=(z-bottom)/max(.001,height)
        nap=.12+.45*shoulder**2+.25*abs(x)/max(.001,width)
        kit.vertex_tints[i]=mix(dark,fade,nap)


def skin(kit, first, colors, elbow, hand):
    if not colors:
        return
    flesh,bruise=map(rgb,colors[2:])
    for i in range(first,len(kit.verts)):
        p=kit.verts[i]
        joint=max(0,1-dist(p,elbow)/.13,1-dist(p,hand)/.065)
        kit.vertex_tints[i]=mix(flesh,bruise,joint*.85)
