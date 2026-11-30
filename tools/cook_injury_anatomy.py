"""Bind split seams, removable parts and organic weapons to triangle corners of each shipped GLB."""
import json
from pathlib import Path
import numpy as np

from build_attacks import Skin
from cook_dungeon_motion import bake, separation_support

ROOT = Path(__file__).resolve().parents[1]
# Each line pairs a removable part and a living weapon. The weapon follows the
# exported combat socket. The removable part retains the original item's UVs.
CAST = """
ambulance_star ray3 siphon
bridle_hound fore.R mandible
candle_ewe head2 crown
carrion_chandler WickHead bellows
catafalque_kite wing.R sail
chasuble_ray ribbon2 siphon
choir_clam valve2 bloom
choir_twin Forearm.R harp
cistern_cantor hind.R bellows
cistern_diver Shin.L siphon
clockglass_widow leg3.L lancet
cradle_widow Shin1.L mandible
flue_keeper Forearm.R bellows
font_hydra neck3 bloom
glass_lecturer Shin.R crown
grave_shingle tail crown
hearse_crab leg3.L mandible
hearth_chimera Shin1.R bellows
hem_threader segment09 siphon
incense_train car5 bellows
ink_surgeon AuxForearm.L lancet
knuckle_pilgrim Forearm.L mandible
lamp_medusa tentacle03 siphon
lantern_garpike fin.R lancet
last_archivist IndexArm crown
last_visitor Arm5 harp
latch_bailiff Shin.L harp
margin_mantis scythe.R lancet
marrow_notary QuillArm lancet
marrow_parasol stilt2 bloom
mirrorgraft MirrorLid.R bloom
mortuary_bellows Forearm.L bellows
night_cartographer Forearm.R harp
obol_wasp wing.R lancet
organ_votary Shin1.R bellows
ossuary_surrogate AuxForearm.R crown
pall_crane wing.R sail
pallbearer_sow hind.L mandible
peal_bat wing.R sail
processional_hart fore.R crown
pulpit_runner Lectern harp
quay_knocker Forearm.R mandible
reliquary_snail shell bloom
rosary_asp head siphon
sacristy_terrapin hind.L crown
salter_of_names Claw.R crown
scarlet_almoner Forearm.R bloom
sexton_scorpion leg2.R lancet
shutter_saint Shutter.R sail
siphon_courser mid.L siphon
sluice_beetle case.R sail
thorn_abbess BoughArm3 crown
tide_chorister Throat bellows
tithe_weight Forearm.L mandible
triptych_lynx tail2 crown
undertow_usher Forearm.R siphon
urn_groom Shin.L bloom
vault_louse leg5.L harp
velum_dancer Shin.R sail
vesper_astronomer Forearm.R harp
vestry_porter Forearm.R bellows
votive_flea spring.R lancet
warden Elbow.R bloom
wax_arbitrator Forearm.L mandible
wheel_penitent Forearm.L harp
widows_oculus LowerLid bloom
window_moth hindwing.R sail
"""


def bind(skin, joint, target):
    """Nearest surface corner on the specified joint stays attached after pose sampling."""
    corners = skin.triangles.ravel()
    choose = np.flatnonzero(skin.joint[corners] == skin.names.index(joint))
    return int(choose[np.linalg.norm(skin.verts[corners[choose]] - target, axis=1).argmin()])


def main(root=None, cast=None, torsos=None):
    root = ROOT if root is None else root
    if cast is None:
        cast = [line.split() for line in CAST.strip().splitlines()]
    actors = json.loads((root/'combat/attacks.json').read_text())['actors']
    catalog = json.loads((root/'review/catalog.json').read_text())
    records = {}
    for slug, part, form in cast:
        skin = Skin(root/catalog[slug]['file'])
        lo, hi = skin.verts.min(axis=0), skin.verts.max(axis=0)
        span = hi-lo
        socket = actors[slug]['sockets']['weapon']
        bind_matrix = np.linalg.inv(skin.inverse[skin.names.index(socket['joint'])])
        emitter = bind(skin, socket['joint'], (bind_matrix @ [*socket['offsetM'], 1])[:3])
        if torsos is None:
            torso = next(n for n in ('Chest','body','Body','Root','Masonry','Hips') if n in skin.names)
        else:
            torso = torsos[slug]
        core = skin.verts[skin.joint == skin.names.index(torso)]
        if not len(core):
            if torsos is not None:
                raise ValueError(f'{slug}: exposed core {torso} has no weighted surface')
            torso = max(skin.names, key=lambda n:np.count_nonzero(skin.joint == skin.names.index(n)))
            core = skin.verts[skin.joint == skin.names.index(torso)]
        clo, chi = core.min(axis=0), core.max(axis=0)
        side = 1 if sum(map(ord, slug)) % 2 else -1
        chest = bind(skin, torso, clo+(chi-clo)*[.5+side*.17,.57,.95])
        assert part in skin.names, (slug, part, skin.names)
        joint = skin.names.index(part)
        selected = (skin.joint[skin.triangles] == joint).all(axis=1)
        assert 0 < selected.sum() < len(selected), slug
        # Contiguous ranges apply even when the rest exporter groups multiple
        # shells under a single bone. Preserve all rigid surface triangles.
        edges = np.flatnonzero(np.diff(np.r_[False, selected, False]))
        runs = [[int(i),int(j-i)] for i,j in edges.reshape(-1,2)]
        ptr = np.linalg.inv(skin.inverse[joint])[:3,3]
        stump = bind(skin, part, ptr)
        corners = skin.triangles.ravel()
        # Use the remaining shell for the wound and the original part for its
        # severance origin. They continue to follow independent joint motion.
        remaining = np.flatnonzero(~np.repeat(selected,3))
        wound = int(remaining[np.linalg.norm(skin.verts[corners[remaining]]-ptr,axis=1).argmin()])
        size = np.clip(np.sort(span)[1]*.26, .095, .46)
        records[slug] = dict(form=form, part=part, corners=int(skin.triangles.size),
            core=chest, weapon=emitter, stump=stump, wound=wound, size=round(float(size),5), side=side,
            height=round(float(span[1]),5), runs=runs)
        clips=[bake(skin,'rupture_'+take,take in ('idle','advance'))
               for take in ('idle','advance','attack','counter')]
        support=separation_support(skin,joint,clips)
        # Corner indices use the same ordering as the removable triangle runs.
        records[slug]['separationSupportCorners']=[int(i) for _,group in support for i in group]
    assert set(records) == set(actors)
    (root/'combat/anatomy.json').write_text(json.dumps(records,indent=1)+'\n')
    print(f'Bound {len(records)} actors, {sum(len(r["runs"]) for r in records.values())} detached surface runs')


if __name__ == '__main__':
    main()
