"""Stable player equipment IDs; all others remain archival save inputs."""
SWORDS=frozenset({'sainted_sabre','hourhand_rapier','vestry_shard','twilight_shear','pallid_moon','last_processional'})
PISTOLS=frozenset({'baroness_glass','condemned_visage','sigil_fingers','vesper_bellows','borrowed_minute','pilgrims_compass'})
RIFLES=frozenset({'dolmen_oracle','abbey_positive','chimes_of_ice','comet_brood','triune_obelisk','rook_of_frost'})
POLEARMS=frozenset({'requiem_crook','tithe_chisel','bone_ladder','mourning_oar','sunken_abbot','merchant_scales'})
ARMOUR=frozenset({'candle_novice','gutter_lamplighter','blind_suturer','reliquary_escort','gate_custodian','moon_paladin'})
def playable_weapon(slug, profile):
    return slug in SWORDS or slug in PISTOLS or slug in RIFLES or slug in POLEARMS
