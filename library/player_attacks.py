"""Authored stroke reads and ranged casts for tracked ossuary weapons."""

# Display name, motion class. The contact for each entry is its own authored GLB disk.
MELEE = {
    'vesper_tollfork': ('Toll the Twin Tines', 'point'),
    'vestry_shard': ('Shard Cut', 'edge'),
    'sextons_knocker': ('Knock at the Gate', 'knuckle'),
    'twilight_shear': ('Closing Shear', 'edge'),
    'archivists_feather': ('Reverse Inscription', 'hook'),
    'requiem_crook': ('Crook of Reprieve', 'long_edge'),
    'cloister_mill': ('Wheel of Office', 'shield'),
    'hearse_lantern': ('Last Light', 'pendulum'),
    'cistern_talon': ('Three-Tooth Rake', 'edge'),
    'pallid_moon': ('Harvest Crescent', 'edge'),
    'court_seal': ('Stamp the Writ', 'hammer'),
    'cadaver_loom': ('Lattice Blow', 'shield'),
    'sainted_sabre': ('Procession Cut', 'edge'),
    'monastic_fan': ('Unfurl the Fan', 'edge'),
    'iron_psalter': ('Bind the Volume', 'shield'),
    'tithe_chisel': ('Divide the Tithe', 'long_edge'),
    'rose_of_thorns': ('Bloom of Thorns', 'knuckle'),
    'hourhand_rapier': ('Last Minute', 'point'),
    'empty_bier': ('Coffin Corner', 'shield'),
    'bone_ladder': ('Harvest the Rungs', 'long_edge'),
    'oubliette_key': ('Turn the Ward', 'hammer'),
    'choir_rattle': ('Rattle the Choir', 'hammer'),
    'auricle_hook': ('Crooked Refrain', 'hook'),
    'merchant_scales': ('Reap the Balance', 'long_edge'),
    'last_processional': ('Three Tapers', 'edge'),
    'salt_wedge': ('Salt the Seal', 'hammer'),
    'fever_spur': ('Fever Star', 'knuckle'),
    'widow_braid': ('Widow’s Cadence', 'edge'),
    'mourning_oar': ('Mourning Sweep', 'long_edge'),
    'shrine_crown': ('Crown of Teeth', 'knuckle'),
    'matins_clapper': ('First Peal', 'pendulum'),
    'embalmer_comb': ('Rake the Shroud', 'hook'),
    'sunken_abbot': ('Anchor Sweep', 'long_edge'),
}

# Minimum continuous displacement of the strike centre and its travel speed
# in metres/seconds. A directional counter also passes the encounter's mark.
# No game-unit threshold is derived from simulated head or camera motion.
STROKES = {
    'point':      (.120,.27,'player_point'),
    'long_point': (.150,.30,'player_point'),
    'knuckle':    (.120,.24,'player_blunt'),
    'shield':     (.120,.26,'player_blunt'),
    'edge':       (.130,.32,'player_edge'),
    'long_edge':  (.200,.38,'player_edge'),
    'hook':       (.120,.29,'player_edge'),
    'hammer':     (.125,.30,'player_blunt'),
    'pendulum':   (.145,.32,'player_blunt'),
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
