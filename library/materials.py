"""Swatch names, sRGB tints and physical surface properties shared by all exports."""
# Tint, roughness and metalness. The atlas is a neutral detail layer under these tints.
SURFACES = {
    'cloth': ('65384d',.92,0), 'iron': ('60606d',.72,.76),
    'bone': ('ded0ae',.62,0), 'brass': ('b38b54',.44,.82),
    'hide': ('8f675b',.77,0), 'blood': ('9c3f46',.31,0),
    'stone': ('8d8791',.90,0), 'glass': ('4b9490',.23,.18),
    'wood': ('815e49',.80,0), 'steel': ('b9c7cb',.34,.88),
    'wax': ('e1b98a',.56,0), 'scale': ('586e73',.58,.12),
    'parchment': ('cdbb99',.88,0), 'leather': ('775146',.71,0),
    'ceramic': ('d9c8bd',.42,0), 'velvet': ('543349',.94,0),
}
NAMES=list(SURFACES)
SIZE=512
CELL=128
GUTTER=6

# These recipes use the same three organic tiles as the rest of the roster.
# Rectangles are expressed in shape-local UVs, before the atlas gutter.
ORGANIC_FINISHES = {
    'hound_coat': ('hide', 'a98672', (0., 0., 1., 1.)),
    'hound_mask': ('hide', 'cdbba0', (0., .12, 1., .92)),
    'shell_outer': ('scale', '819c96', (0., 0., 1., 1.)),
    'shell_inner': ('scale', 'e2cdc0', (.25, .58, .75, .98)),
    'choir_flesh': ('blood', 'bd6d71', (0., 0., 1., 1.)),
}

SURFACE_FINISHES = {
    **ORGANIC_FINISHES,
    'reservoir_copper': ('brass', 'a46b48', (0., 0., 1., 1.)),
}

def surface_tint(name):
    if name in SURFACE_FINISHES:
        return SURFACE_FINISHES[name][1]
    return SURFACES[name][0]

def atlas_uv(name, uv):
    # Blender uses bottom-left origins. PNG rows and glTF texture v start at the top.
    w=CELL-2*GUTTER-1
    u,v=uv
    if name in SURFACE_FINISHES:
        name,_,(u0,v0,u1,v1)=SURFACE_FINISHES[name]
        u,v=u0+(u1-u0)*u,v0+(v1-v0)*v
    tile=NAMES.index(name)
    return ((CELL*(tile%4)+GUTTER+.5+w*u)/SIZE,
            1-(CELL*(tile//4)+GUTTER+.5+w*(1-v))/SIZE)
