"""Select authored thin tissue while baking the enemy atlas material stream."""
import numpy as np


# A material and a skin joint together identify a surface in the shipped GLBs.
# These are the linear RGB bytes of the exported library/materials.py swatches.
SWATCHES = {
    'cloth': (0, (33, 10, 19)),
    'hide': (4, (70, 35, 27)),
    'coat': (4, (101, 61, 43)),
    'pale_hide': (4, (156, 127, 90)),
    'flesh': (5, (130, 39, 42)),
    'wax': (10, (192, 124, 65)),
    'blood': (5, (85, 13, 16)),
    'glass': (7, (18, 76, 71)),
    'shell_inner': (11, (194, 156, 134)),
    'shell_outer': (11, (56, 85, 78)),
    'leather': (13, (47, 21, 16)),
    'parchment': (12, (156, 127, 81)),
    'velvet': (15, (23, 8, 17)),
}

# Keep selections local to the limb even where the same atlas swatch is used on
# an opaque torso or garment. Each tuple lists joints followed by eligible dyes.
WINGS = ('wing.L', 'wing.R')
FINS = ('fin.L', 'fin.R')
SURFACES = {
    'window_moth': [(('hindwing.L', 'hindwing.R'), ('cloth',)),
                    (('forewing.L', 'forewing.R'), ('flesh',))],
    'peal_bat': [(WINGS, ('hide',)), (('head',), ('flesh',))],  # wing and nose leaves
    'obol_wasp': [(WINGS, ('glass',))],  # translucent flight panels above the coins
    'processional_hart': [(('head',), ('velvet', 'pale_hide', 'coat', 'leather'))],  # dewlap and ear linings
    'chasuble_ray': [(FINS, ('cloth',)), (('body',), ('flesh',))],  # fins and gills
    'pall_crane': [(('head',), ('flesh', 'leather'))],  # bare gular pouch
    'font_hydra': [(('neck1', 'neck2', 'neck3'), ('shell_inner', 'flesh'))],
    'rosary_asp': [(('neck',), ('cloth', 'shell_inner'))],  # expandable hood
    'cistern_cantor': [(('hind.L', 'hind.R'), ('shell_outer', 'flesh')),
                       (('head',), ('blood',))],  # foot webbing and paired vocal sacs
    'lantern_garpike': [(('body',), ('shell_inner', 'cloth')),  # dorsal fin
                        (('head',), ('shell_outer', 'flesh'))],  # opercula
    'siphon_courser': [(('body',), ('flesh',))],  # lateral leaflets
    'incense_train': [(('car1', 'car3', 'car5'), ('flesh',))],  # vent valves
    'reliquary_snail': [(('body',), ('shell_inner', 'flesh'))],  # mantle
    'marrow_parasol': [(('hood',), ('flesh', 'shell_inner'))],  # cap lamellae
    'lamp_medusa': [(('body',), ('shell_inner',))],  # lappet exterior
    'hearse_crab': [(('body',), ('shell_outer',))],  # branchial flap exterior
    'sluice_beetle': [(('case.L', 'case.R'), ('parchment', 'leather'))],  # underwing
    'candle_ewe': [(('head1', 'head2', 'head3'), ('flesh', 'pale_hide'))],  # ear linings
    'velum_dancer': [(('Forearm.L', 'Forearm.R'), ('cloth',))],  # cloth fan pleats
    'undertow_usher': [(('Forearm.R',), ('hide',))],  # spread hand web
}


def _islands(position, triangles):
    """Group a swatch's triangles by shared position, reconnecting UV and normal seams."""
    if not len(triangles):
        return
    vertices, corner = np.unique(position[triangles.ravel()], axis=0, return_inverse=True)
    parent = np.arange(len(vertices))

    def root(i):
        while parent[i] != i:
            parent[i] = parent[parent[i]]
            i = parent[i]
        return i

    for a, b, c in corner.reshape(-1, 3):
        first = root(a)
        parent[root(b)] = first
        parent[root(c)] = first
    labels = np.array([root(i) for i in corner[::3]])
    for label in np.unique(labels):
        yield np.unique(triangles[labels == label])


def _swatch(tiles, rgb, surface):
    tile, tint = SWATCHES[surface]
    return (tiles == tile) & np.all(rgb == tint, axis=1)


def membrane_mask(slug, tiles, rgb, joints, position, indices):
    """Return one flag per vertex of the exported rest mesh (glTF Y-up, metres)."""
    selected = np.zeros(len(tiles), dtype=bool)
    for bones, swatches in SURFACES.get(slug, ()):
        on_joint = np.isin(joints, bones)
        for surface in swatches:
            selected |= on_joint & _swatch(tiles, rgb, surface)

    if slug in ('lamp_medusa', 'hearse_crab'):
        # Follow the dyed outside of a two-sided leaflet across its UV seam to
        # the flesh lining. The veins and palps use that same flesh in isolation.
        candidates = selected | ((joints == 'body') & _swatch(tiles, rgb, 'flesh'))
    elif slug == 'peal_bat':
        # Finish the nose leaves; the adjoining muzzle also uses the pale dye.
        candidates = (joints == 'head') & (selected | _swatch(tiles, rgb, 'pale_hide'))
    elif slug == 'last_visitor':
        on_arm = np.isin(joints, [f'Arm{i}' for i in range(6)])
        selected |= on_arm & _swatch(tiles, rgb, 'hide')
        # The rim joins the red face of the fenestrated web. The circular
        # elbow and the pendulum's two lobes are independent red components.
        candidates = selected | (on_arm & _swatch(tiles, rgb, 'blood'))
    elif slug == 'cradle_widow':
        candidates = (joints == 'Root') & _swatch(tiles, rgb, 'wax')
    elif slug == 'velum_dancer':
        candidates = np.isin(joints, ('Forearm.L', 'Forearm.R')) & _swatch(tiles, rgb, 'wax')
    else:
        return selected

    triangles = np.asarray(indices).reshape(-1, 3)
    for ids in _islands(position, triangles[candidates[triangles].all(axis=1)]):
        if slug == 'cradle_widow':
            # Egg diameters are .080, .102 and .130 m; the underlying swaddle is .200 m.
            keep = np.ptp(position[ids, 0]) < .15
        elif slug == 'velum_dancer':
            # The folded wax panels are 12 mm thick; the palm and forearm exceed 100 mm.
            keep = np.ptp(position[ids, 2]) < .016
        else:
            keep = selected[ids].any()
        if keep:
            selected[ids] = True
    return selected
