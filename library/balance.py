"""First-pass combat tuning in kilograms and Dungeon Master-style display points."""

# The list is ordered by encounter band, from the entry ward to the deep ossuary.
ENCOUNTER_BANDS = (
    'votive_flea marrow_notary carrion_chandler hem_threader urn_groom obol_wasp bridle_hound window_moth salter_of_names peal_bat wheel_penitent',
    'cistern_cantor choir_clam grave_shingle velum_dancer sluice_beetle quay_knocker marrow_parasol night_cartographer rosary_asp organ_votary lamp_medusa knuckle_pilgrim',
    'ambulance_star candle_ewe catafalque_kite chasuble_ray cistern_diver cradle_widow flue_keeper hearse_crab incense_train last_archivist margin_mantis pall_crane scarlet_almoner sexton_scorpion siphon_courser vault_louse',
    'choir_twin clockglass_widow glass_lecturer hearth_chimera ink_surgeon lantern_garpike latch_bailiff mortuary_bellows ossuary_surrogate pallbearer_sow pulpit_runner reliquary_snail sacristy_terrapin shutter_saint tide_chorister triptych_lynx undertow_usher vestry_porter widows_oculus',
    'font_hydra last_visitor mirrorgraft processional_hart thorn_abbess tithe_weight vesper_astronomer warden wax_arbitrator',
)

ARMOURED = set('hearse_crab sluice_beetle sacristy_terrapin grave_shingle reliquary_snail latch_bailiff tithe_weight warden vault_louse'.split())
FRAGILE = set('window_moth peal_bat obol_wasp votive_flea marrow_parasol glass_lecturer marrow_notary'.split())
ATTUNED = {
    'fire': 'candle_ewe carrion_chandler flue_keeper hearth_chimera mortuary_bellows',
    'poison': 'clockglass_widow cradle_widow cistern_cantor rosary_asp sexton_scorpion hem_threader marrow_parasol ink_surgeon',
    'magic': 'choir_clam font_hydra glass_lecturer lamp_medusa last_visitor mirrorgraft scarlet_almoner shutter_saint thorn_abbess vesper_astronomer widows_oculus choir_twin',
}
# Carry mass is authored for the actual silhouette/material, including counterweights.
WEIGHT_KG = {
    'abbey_positive':3.8,'archivists_feather':.3,'auricle_hook':.6,'baroness_glass':.9,
    'bone_ladder':2.35,'borrowed_minute':.8,'cadaver_loom':1.8,'chimes_of_ice':3.2,
    'choir_diadem':2.4,'choir_rattle':1.3,'circuit_censer':1.1,'cistern_talon':.7,
    'cloister_mill':2.8,'comet_brood':3.7,'condemned_visage':1.1,'court_seal':2.3,
    'dolmen_oracle':4.1,'eclipse_monocle':.6,'embalmer_comb':.4,'empty_bier':2.6,
    'fever_spur':.6,'fog_horn':4.2,'hearse_lantern':1.4,'heart_of_rain':2.2,
    'hourhand_rapier':1.0,'hypnotists_plumb':1.8,'iron_psalter':2.4,'last_processional':1.25,
    'matins_clapper':1.9,'merchant_scales':2.7,'monastic_fan':.7,'mortuary_orrery':1.4,
    'mourning_oar':2.55,'ossicle_hive':3.6,'oubliette_key':1.9,'pallid_moon':1.35,
    'pilgrims_compass':.7,'pilgrims_shell':1.6,'rag_herald':1.5,'requiem_crook':2.05,
    'rite_chalice':.9,'rook_of_frost':3.3,'rose_of_thorns':.6,'rose_window':1.6,
    'sainted_sabre':1.2,'salt_wedge':2.8,'sextons_knocker':1.1,'shrine_crown':.9,
    'shrouded_wheel':2.5,'sigil_fingers':.8,'signal_vesper':1.7,'star_almanac':2.0,
    'sunken_abbot':3.65,'tide_conch':1.2,'tithe_chisel':3.20,'trinity_flame':1.0,
    'triune_obelisk':4.6,'twilight_shear':1.2,'vesper_bellows':.9,'vesper_tollfork':.9,
    'vestry_shard':.9,'votive_moth':1.2,'widow_braid':.8,
    'witness_spindle':3.9,'writ_of_storms':2.3,
}

# Mass fractions and defence vary by anatomical slot. Values are local to the
# piece struck, so wearing a heavy chest cannot protect an uncovered forearm.
SLOTS = ('head','body','arms','legs')
ARMOUR = {
    'cloth': ((.35,1.1,.45,.65), (6,9,5,7)),
    'leather': ((.7,2.8,1.15,1.75), (17,22,15,18)),
    'mail': ((1.8,6.5,2.35,3.0), (31,37,28,30)),
    'plate': ((2.5,8.0,3.4,4.4), (46,54,40,44)),
}
# Coverage and mass adjustments, magical and fire ward, poison resistance.
SET_TRIM = {
    'candle_novice':(0,1.0,3,12,1),'shroud_reader':(-1,.88,12,1,3),
    'moth_cantor':(-2,.79,15,2,3),'bell_verger':(4,1.27,6,5,2),
    'astral_penitent':(2,1.11,16,2,2),'ash_physician':(2,1.19,3,9,15),
    'choir_widow':(0,.95,14,3,4),'bone_lectern':(3,1.15,10,5,3),
    'gutter_lamplighter':(0,1.,2,13,2),'blind_suturer':(-2,.91,3,3,13),
    'rook_courier':(-3,.83,5,3,2),'marsh_pilgrim':(0,1.04,3,1,16),
    'key_bailiff':(3,1.14,4,6,3),'tallow_cooper':(4,1.21,1,2,6),
    'salt_dowser':(-1,.92,12,1,6),'glass_falconer':(-1,.97,13,4,3),
    'tithe_reeve':(1,1.08,3,7,2),'thistle_lancer':(-2,.92,4,3,11),
    'reliquary_escort':(2,1.12,13,5,3),'censer_bearer':(0,1.03,6,15,4),
    'ink_executioner':(2,1.09,4,3,12),'spindle_guard':(3,1.15,6,6,4),
    'leech_warden':(-2,.91,2,4,17),'chain_psalmist':(-3,.92,16,2,3),
    'gate_custodian':(4,1.13,4,9,3),'ossuary_ox':(6,1.24,2,4,5),
    'mirror_duellist':(-4,.83,17,6,3),'organ_sentinel':(1,1.08,7,13,3),
    'funeral_rook':(3,1.12,9,7,5),'gilded_scarab':(-2,.91,9,6,13),
    'thorn_regent':(0,1.,6,5,15),'moon_paladin':(-2,.96,18,7,3),
}
