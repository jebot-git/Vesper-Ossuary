"""Lane patterns in the frozen aim plane of a two-metre dungeon square."""

# Each point gives the projected X/Y displacement in metres at the player's
# locked guard plane. Flight time controls when a row crosses that plane.
def row(delay, arrival, points):
    return [
        {'delayFrames': delay, 'flightSeconds': arrival, 'targetOffsetM': [x, y],
         'projectile': kind, 'source': 'left' if x < -.1 else 'right' if x > .1 else 'middle'}
        for x, y, kind in points
    ]

H, C = 'hazard', 'catch'
PATTERNS = {
    'single_note': {
        'safeOffsetM': [.30,0],
        'shots': row(0,.83,[(0,0,C)]),
    },
    'split_chorus': {
        'safeOffsetM': [-.24, -.18],
        'shots': row(0,.74,[(-.74,.06,H),(.74,.06,H)]) +
                 row(2,1.04,[(-.48,.19,H),(0,0,C),(.48,.19,H)]),
    },
    'organ_steps': {
        'safeOffsetM': [.25,-.18],
        'shots': row(0,.72,[(-.62,.27,H),(-.26,.16,H)]) +
                 row(2,.98,[(0,0,C),(.40,.22,H)]) +
                 row(4,1.18,[(.72,.36,H)]),
    },
    'hanging_bells': {
        'safeOffsetM': [-.30,0],
        'shots': row(0,.76,[(-.53,.43,H),(.53,.43,H)]) +
                 row(3,1.04,[(-.57,-.26,H),(0,.06,C),(.57,-.26,H)]),
    },
    'broken_crown': {
        'safeOffsetM': [.30,0],
        'shots': row(0,.71,[(-.70,0,H),(-.45,.32,H),(0,.46,H),(.60,.35,H)]) +
                 row(2,1.04,[(0,-.04,C)]),
    },
    'candles_in_pairs': {
        'safeOffsetM': [-.30,.04],
        'shots': row(0,.76,[(-.64,-.12,H),(.37,-.12,H)]) +
                 row(4,1.02,[(0,.04,C),(.66,.18,H)]),
    },
    'opening_gate': {
        'safeOffsetM': [.30,-.05],
        'shots': row(0,.78,[(-.57,-.18,H),(-.57,.19,H),(.75,-.18,H),(.75,.19,H)]) +
                 row(3,1.08,[(0,.06,C)]),
    },
}
PATTERN_CAST = {
    'split_chorus': 'choir_twin font_hydra lamp_medusa mirrorgraft last_visitor',
    'organ_steps': 'organ_votary tide_chorister incense_train peal_bat',
    'hanging_bells': 'candle_ewe flue_keeper glass_lecturer chasuble_ray marrow_parasol',
    'broken_crown': 'window_moth vesper_astronomer scarlet_almoner clockglass_widow',
    'candles_in_pairs': 'carrion_chandler cistern_cantor reliquary_snail urn_groom choir_clam',
    'opening_gate': 'cistern_diver hearth_chimera mortuary_bellows shutter_saint widows_oculus',
}
ASSIGNMENT = {slug: key for key, cast in PATTERN_CAST.items() for slug in cast.split()}

# Separate articulated fixtures share a volley. Left/right here means the
# sign of the aim-plane offset, in enemy-model X, not the actor's hand names.
BANKS = {
    'widows_oculus': ('Emitter.L','Emitter.L','Emitter.R'),
    'lamp_medusa': ('emitter.L','emitter.R','emitter.R'),
    'mirrorgraft': ('ChoirEye1','ChoirEye2','ChoirEye3'),
    'font_hydra': ('neck1','neck2','neck3'),
    'last_visitor': ('Arm4','Body','Arm5'),
    'candle_ewe': ('head1','head2','head3'),
    'shutter_saint': ('Root','Root','Root'),
}
