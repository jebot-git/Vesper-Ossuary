"""The thirty-two workshops of the ossuary. Each ensemble names its cut and fittings."""
from dataclasses import dataclass

SLOTS = ('head','body','arms','legs')

@dataclass(frozen=True)
class Ensemble:
    name: str
    weight_class: str
    shell: str
    lining: str
    hardware: str
    head: str
    body: str
    arms: str
    legs: str
    emblem: str

def set_of(name,kind,palette,cuts,emblem):
    return Ensemble(name,kind,*palette.split(),*cuts.split(),emblem)

SETS = {
    'candle_novice':set_of('Candle Novice','cloth','wax cloth brass','wick surplice ties gaiters','flame'),
    'shroud_reader':set_of('Shroud Reader','cloth','parchment velvet iron','veil stole cuffs wraps','page'),
    'moth_cantor':set_of('Moth Cantor','cloth','velvet scale bone','moth wings petals split','moth'),
    'bell_verger':set_of('Bell Verger','cloth','brass cloth wood','bell bellcoat bells boots','bell'),
    'astral_penitent':set_of('Astral Penitent','cloth','scale velvet brass','crescent cope stars gaiters','moon'),
    'ash_physician':set_of('Ash Physician','cloth','ceramic hide iron','beak apron vials clogs','vial'),
    'choir_widow':set_of('Choir Widow','cloth','velvet cloth ceramic','wimple mantle cuffs split','tear'),
    'bone_lectern':set_of('Bone Lectern','cloth','bone parchment wood','mitre folio pages wraps','page'),
    'gutter_lamplighter':set_of('Gutter Lamplighter','leather','leather cloth brass','lamp shortcoat lamps boots','flame'),
    'blind_suturer':set_of('Blind Suturer','leather','hide velvet steel','wrap apron ties gaiters','stitch'),
    'rook_courier':set_of('Rook Courier','leather','iron leather bone','rook wings quills split','quill'),
    'marsh_pilgrim':set_of('Marsh Pilgrim','leather','scale hide brass','brim pouch cuffs waders','reed'),
    'key_bailiff':set_of('Key Bailiff','leather','leather velvet brass','key capstan keys boots','key'),
    'tallow_cooper':set_of('Tallow Cooper','leather','wood hide brass','hoop barrel bands clogs','wheel'),
    'salt_dowser':set_of('Salt Dowser','leather','parchment leather iron','fork stole forks waders','fork'),
    'glass_falconer':set_of('Glass Falconer','leather','glass hide steel','falcon shortcoat fins cuisses','eye'),
    'tithe_reeve':set_of('Tithe Reeve','mail','iron cloth brass','scale scales scales cuisses','coin'),
    'thistle_lancer':set_of('Thistle Lancer','mail','scale velvet steel','thistle collar spurs tassets','thorn'),
    'reliquary_escort':set_of('Reliquary Escort','mail','brass leather ceramic','lantern shrine lamps boots','arch'),
    'censer_bearer':set_of('Censer Bearer','mail','steel cloth brass','censer bellcoat bells cuisses','smoke'),
    'ink_executioner':set_of('Ink Executioner','mail','iron velvet steel','hood mantle fins tassets','tear'),
    'spindle_guard':set_of('Spindle Guard','mail','steel scale brass','spindle capstan forks greaves','spindle'),
    'leech_warden':set_of('Leech Warden','mail','hide scale iron','goggle pouch vials waders','vial'),
    'chain_psalmist':set_of('Chain Psalmist','mail','iron parchment bone','psalter folio pages wraps','stitch'),
    'gate_custodian':set_of('Gate Custodian','plate','iron cloth brass','gate cuirass keys greaves','key'),
    'ossuary_ox':set_of('Ossuary Ox','plate','bone leather iron','ox barrel spurs cuisses','horn'),
    'mirror_duellist':set_of('Mirror Duellist','plate','steel velvet glass','mirror plaque petals greaves','eye'),
    'organ_sentinel':set_of('Organ Sentinel','plate','brass scale wood','pipes shrine pipes tassets','reed'),
    'funeral_rook':set_of('Funeral Rook','plate','iron leather steel','tower collar scales boots','arch'),
    'gilded_scarab':set_of('Gilded Scarab','plate','brass scale glass','scarab wings fins greaves','scarab'),
    'thorn_regent':set_of('Thorn Regent','plate','steel cloth brass','crown cope stars tassets','thorn'),
    'moon_paladin':set_of('Moon Paladin','plate','ceramic velvet steel','lunar plaque bands split','moon'),
}
