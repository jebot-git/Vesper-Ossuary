// Each key is a joint named by combat/attacks.json. Each value owns the
// remodel triangles sampled for the corresponding weapon, emitter or ward.
// Repeated lane names in the attack manifest intentionally use one emitter.
export const denizenBindings = {
  ink_surgeon: {'Forearm.R':'HandL', Head:'Mask'}, // Negative-X shears
  flue_keeper: {'Forearm.L':'LanternLight', Head:'Mask'},
  cistern_diver: {'Forearm.R':'BrassNozzle', Head:'Mask'},
  marrow_notary: {QuillArm:'LivingQuill', Root:'NotarialSeal'},
  carrion_chandler: {WickHead:'RisingWick'},
  mortuary_bellows: {'Forearm.R':'BellowsMouth', Head:'Mask'},
  glass_lecturer: {'Forearm.R':'StaffLamp', Head:'Mask'},
  vestry_porter: {'Forearm.R':'HandR', Chest:'Sternum'}, // Hanging ring
  shutter_saint: {'Shutter.L':'RelicDoorR', Root:'AltarEye'},
  tide_chorister: {Throat:'Chorale'},
  choir_twin: {Head:'Mask'},
  vesper_astronomer: {'Forearm.L':'TelescopeLens', Head:'Mask'},
  thorn_abbess: {BoughArm2:'Crozier2', Root:'BarkMask'},
  salter_of_names: {'Claw.L':'SaltClawR', Root:'SaltSeam'},
  organ_votary: {PipeBank:'SpeakingStops'},
  night_cartographer: {'Forearm.R':'HandR', Head:'Mask'}, // Survey rod
  tithe_weight: {'Forearm.L':'HandR', Chest:'CalcifiedHeart'},
  latch_bailiff: {KeyBit:'KeyTeeth', WardSeal:'WaxSeal'},
  wheel_penitent: {'Forearm.L':'HandR', Chest:'Sternum'}, // Spade
  urn_groom: {'Forearm.L':'Phial', Head:'Mask'},
  wax_arbitrator: {'Forearm.L':'HandR', Head:'Mask'}, // Gavel
  quay_knocker: {'Forearm.L':'HandR', Head:'Mask'},
  undertow_usher: {'Forearm.L':'HandR', Head:'Mask'}, // Forked sceptre
  velum_dancer: {'Forearm.L':'HandL', Head:'Mask'}, // Raised fan
  knuckle_pilgrim: {'Forearm.L':'HandR', Head:'Mask'},
  mirrorgraft: {ChoirEye1:'ChoirMirror1', ChoirEye2:'ChoirMirror2',
    ChoirEye3:'ChoirMirror3', ReturnIris:'SplitIris'},
  scarlet_almoner: {'Forearm.L':'CollectionBowl', Head:'Mask'},
  ossuary_surrogate: {'AuxForearm.R':'AuxiliaryL', Head:'Mask'},
  last_archivist: {PressJaw:'ScrewPress', IndexArm:'Index'},
  pulpit_runner: {LanceArm:'SermonLance', Lectern:'Pulpit'},
  hearth_chimera: {FurnaceJaw:'FireDoor'},
  cradle_widow: {Jaw:'Chelicerae'},
};
