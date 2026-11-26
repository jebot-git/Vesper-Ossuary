"""Authored stroke reads and ranged casts for tracked ossuary weapons."""

# Display name, motion class. The contact for each entry is its own authored GLB disk.
MELEE = {
    'vesper_tollfork': ('Toll the Twin Tines', 'point'),
    'vestry_shard': ('Shard Prick', 'point'),
    'sextons_knocker': ('Knock at the Gate', 'knuckle'),
    'twilight_shear': ('Closing Shear', 'edge'),
    'archivists_feather': ('Reverse Inscription', 'hook'),
    'requiem_crook': ('Crook of Reprieve', 'hook'),
    'cloister_mill': ('Wheel of Office', 'shield'),
    'hearse_lantern': ('Last Light', 'pendulum'),
    'cistern_talon': ('Three-Tooth Rake', 'edge'),
    'pallid_moon': ('Harvest Crescent', 'long_edge'),
    'court_seal': ('Stamp the Writ', 'hammer'),
    'cadaver_loom': ('Lattice Blow', 'shield'),
    'sainted_sabre': ('Procession Cut', 'edge'),
    'monastic_fan': ('Unfurl the Fan', 'edge'),
    'iron_psalter': ('Bind the Volume', 'shield'),
    'tithe_chisel': ('Divide the Tithe', 'long_edge'),
    'rose_of_thorns': ('Bloom of Thorns', 'knuckle'),
    'hourhand_rapier': ('Last Minute', 'point'),
    'empty_bier': ('Coffin Corner', 'shield'),
    'bone_ladder': ('Rung and Tine', 'long_point'),
    'oubliette_key': ('Turn the Ward', 'hammer'),
    'choir_rattle': ('Rattle the Choir', 'hammer'),
    'auricle_hook': ('Crooked Refrain', 'hook'),
    'merchant_scales': ('Settle the Balance', 'pendulum'),
    'last_processional': ('Three Tapers', 'long_point'),
    'salt_wedge': ('Salt the Seal', 'hammer'),
    'fever_spur': ('Fever Star', 'knuckle'),
    'widow_braid': ('Widow’s Cadence', 'edge'),
    'mourning_oar': ('Paddle of Mourning', 'long_edge'),
    'shrine_crown': ('Crown of Teeth', 'knuckle'),
    'matins_clapper': ('First Peal', 'pendulum'),
    'embalmer_comb': ('Rake the Shroud', 'hook'),
    'sunken_abbot': ('Anchor Sweep', 'long_edge'),
}

# Minimum continuous displacement of the strike centre and its travel speed
# in metres/seconds. A directional counter also passes the encounter's mark.
# No game-unit threshold is derived from simulated head or camera motion.
STROKES = {
    'point':      (.065,.36,'player_point'),
    'long_point': (.105,.40,'player_point'),
    'knuckle':    (.050,.32,'player_blunt'),
    'shield':     (.060,.34,'player_blunt'),
    'edge':       (.090,.42,'player_edge'),
    'long_edge':  (.140,.50,'player_edge'),
    'hook':       (.075,.38,'player_edge'),
    'hammer':     (.085,.40,'player_blunt'),
    'pendulum':   (.100,.42,'player_blunt'),
}

# Opportunity glyphs use encounter right, up and player-to-target axes.
# Alternating marks give short grip styles a complete stroke before reversal.
COUNTER_MARKS = {
    'point': ('inward','rise_right'), 'long_point': ('inward','left'),
    'knuckle': ('inward','rise_left'), 'shield': ('right','inward'),
    'edge': ('fall_right','rise_left','right'), 'long_edge': ('left','fall_right'),
    'hook': ('rise_right','left'), 'hammer': ('down','rise_left'),
    'pendulum': ('right','fall_left'),
}
MARK_DIRECTIONS = {
    'inward':[0,0,1], 'left':[-1,0,0], 'right':[1,0,0], 'down':[0,-1,0],
    'rise_left':[-.707107,.707107,0], 'rise_right':[.707107,.707107,0],
    'fall_right':[.707107,-.707107,0], 'fall_left':[-.707107,-.707107,0],
}

# Nominal fire only. A captured enemy bolt always returns on the shared
# combat profile, so changing equipment preserves the enemy's riposte window.
CASTS = {
    'pistol':   ('sigil_round', 'player_cast', 5.6, .066),
    'rifle':    ('choir_lance', 'player_cast', 7.0, .050),
    'crossbow': ('votive_quarrel', 'player_loose', 6.2, .058),
    'relic':    ('ward_orb', 'player_focus', 4.8, .080),
}
