"""Cook the remodeled roster's VDM4 and anatomical surface bindings in an isolated pack."""
import argparse
from hashlib import sha256
import json
from pathlib import Path
import struct
import sys
from tempfile import TemporaryDirectory

import numpy as np

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'tools'))
from build import active_residents, SPECIALS
from build_attacks import Skin
import cook_dungeon_motion
import cook_injury_anatomy

# Stable names from the Three.js recipes, before the exporter assigns socket aliases.
# Each detachable joint carries a complete terminal piece. The core remains on
# the survivor even when a split occurs on the weapon-bearing side.
BINDINGS = """
ambulance_star thorax ray3
bridle_hound thorax cannon0R
candle_ewe thorax candleFace1
carrion_chandler TallowFoot WaxTrain
catafalque_kite thorax funeralFanR
chasuble_ray thorax ribbon2
choir_clam thorax rearValve
choir_twin Sternum HandR
cistern_cantor thorax haunchR
cistern_diver Sternum ShinL
clockglass_widow thorax tibiaL2
cradle_widow Thorax TarsusL1
doppelganger Spine Elbow.R
flue_keeper Sternum HandR
font_hydra thorax fontMouth2
glass_lecturer Sternum ShinR
grave_shingle thorax cannon1L
hearse_crab thorax tibiaL2
hearth_chimera Firebox TarsusR1
hem_threader loop3 loop9
incense_train segment3 leg5R
ink_surgeon Sternum AuxiliaryL
knuckle_pilgrim Sternum HandL
lamp_medusa thorax pendant3
lantern_garpike thorax caudal
last_archivist BookCart Index
last_visitor Lantern Arm5
latch_bailiff Sternum ShinL
margin_mantis thorax raptorialR
marrow_notary Ledger LivingQuill
marrow_parasol cranium stilt2
mimic Coffer Foot11
mirrorgraft Sternum HandR
mortuary_bellows Sternum HandL
night_cartographer Sternum HandR
obol_wasp thorax obolWingR
organ_votary SoundChest TarsusR1
ossuary_surrogate Sternum AuxiliaryR
pall_crane thorax covertsR
pallbearer_sow thorax cannon1L
peal_bat thorax flightR
processional_hart thorax cannon0R
pulpit_runner Pulpit SermonLance
quay_knocker Sternum HandR
reliquary_snail thorax spiral
rosary_asp thorax hoodL
sacristy_terrapin thorax cannon1L
salter_of_names SaltShell SaltClawR
scarlet_almoner Sternum HandR
sexton_scorpion thorax tibiaR2
shutter_saint Tabernacle RelicDoorR
siphon_courser thorax cannon1L
sluice_beetle thorax tibiaR0
thorn_abbess RootCrown Crozier3
tide_chorister Coil Tail
tithe_weight Sternum HandL
triptych_lynx thorax tail2
undertow_usher Sternum HandR
urn_groom Sternum ShinL
vault_louse thorax tibiaL4
velum_dancer Sternum ShinR
vesper_astronomer Sternum HandR
vestry_porter Sternum HandR
votive_flea thorax heelR
warden Chest Elbow.R
wax_arbitrator Sternum HandL
wheel_penitent Sternum HandR
widows_oculus Housing LowerLid
window_moth thorax streamerR
"""


def prepare(stage, roster):
    actors = json.loads((roster/'manifest.json').read_text())['actors']
    forms = {slug: form for slug, _, form in (row.split() for row in cook_injury_anatomy.CAST.strip().splitlines())}
    forms.update(mimic='mandible', doppelganger='harp')
    bindings = {slug: (core, part) for slug, core, part in (row.split() for row in BINDINGS.strip().splitlines())}
    expected = active_residents() | SPECIALS
    if ({r['id'] for r in actors} != expected or len(actors) != len(expected)
            or not expected <= bindings.keys() or not expected <= forms.keys()):
        raise ValueError('Incomplete remodel anatomy roster')
    for directory in ('combat','review','assets/enemies','dungeon'):
        (stage/directory).mkdir(parents=True)
    catalog, attacks, details = {}, {}, {}
    for row in actors:
        slug = row['id']
        # Runtime identity follows the production actor while output stays isolated.
        asset = f'assets/enemies/{slug}.glb' if slug != 'warden' else 'assets/warden.glb'
        src = (roster/row['file']).resolve()
        (stage/asset).symlink_to(src)
        core, part = bindings[slug]
        catalog[slug] = {'file': asset}
        attacks[slug] = {'sockets': row['sockets']}
        rig = row['rig']
        details[slug] = {'asset': asset, 'sourceSHA256': sha256(src.read_bytes()).hexdigest(),
                         'torso': rig[core]['joint'], 'part': rig[part]['joint'], 'form': forms[slug]}
    (stage/'review/catalog.json').write_text(json.dumps(catalog))
    (stage/'combat/attacks.json').write_text(json.dumps({'actors': attacks}))
    return details


def verify(stage, details):
    anatomy = json.loads((stage/'combat/anatomy.json').read_text())
    attacks = json.loads((stage/'combat/attacks.json').read_text())['actors']
    with (stage/'dungeon/denizen-motion.bin').open('rb') as stream:
        def unpack(fmt):
            return struct.unpack(fmt, stream.read(struct.calcsize(fmt)))
        def array(dtype, count):
            data = np.frombuffer(stream.read(np.dtype(dtype).itemsize*count), dtype)
            if len(data) != count or not np.isfinite(data).all():
                raise ValueError('Truncated or non-finite native motion payload')
            return data

        if unpack('<4sI') != (b'VDM4', len(details)):
            raise ValueError('Wrong native archive header')
        seen = set()
        for _ in details:
            path = stream.read(unpack('<H')[0]).decode()
            slug = Path(path).stem
            record, binding = anatomy[slug], details[slug]
            if path != binding['asset'] or slug in seen:
                raise ValueError(f'Incorrect runtime model key {path}')
            seen.add(slug)
            skin = Skin(stage/path)
            corners = skin.triangles.ravel()
            if unpack('<II') != (len(corners), len(skin.names)):
                raise ValueError(f'{slug}: incorrect native skin dimensions')
            membership = array('u1',len(corners))
            np.testing.assert_array_equal(membership,skin.joint[corners])
            detached = skin.names.index(binding['part'])
            torso = skin.names.index(binding['torso'])
            removed = np.zeros(len(corners), dtype=bool)
            for start, length in record['runs']:
                removed[3*start:3*(start+length)] = True
            np.testing.assert_array_equal(removed,membership == detached)
            if (record['part'] != binding['part'] or record['corners'] != len(corners)
                    or not 0 < removed.sum() < len(corners) or not removed[record['stump']]
                    or removed[record['wound']] or removed[record['core']] or membership[record['core']] != torso):
                raise ValueError(f'{slug}: injury corner does not follow its intended surface')
            sockets = attacks[slug]['sockets']
            if unpack('<B')[0] != len(sockets):
                raise ValueError(f'{slug}: socket count')
            for _ in sockets:
                name = stream.read(unpack('<B')[0]).decode()
                joint, *point = unpack('<B3f')
                socket = sockets[name]
                assert skin.names[joint] == socket['joint']
                local = np.linalg.inv(skin.inverse[joint]) @ [*socket['offsetM'],1]
                np.testing.assert_allclose(point,local[:3],atol=1e-5)
            assert membership[record['weapon']] == skin.names.index(sockets['weapon']['joint'])
            base = ['vigil','procession'] if slug=='warden' else ['idle','advance']
            attack = next(n for n in skin.clips if n.startswith('attack_'))
            for clip in base+[attack,'counter','rupture_idle','rupture_advance','rupture_attack','rupture_counter','stagger']:
                frames, = unpack('<I')
                if frames != skin.duration_frames(clip)+1 or not 2 <= frames <= 600:
                    raise ValueError(f'{slug}: clip length for {clip}')
                array('<f4',frames*len(skin.names)*12)
            joint, groups = unpack('<BB')
            assert joint == detached
            support = record['separationSupportCorners']
            verified = []
            for _ in range(groups):
                joint, count = unpack('<BH')
                indices = [i for i in support if membership[i] == joint]
                assert len(indices) == count
                np.testing.assert_allclose(array('<f4',count*3).reshape(-1,3),skin.verts[corners[indices]],atol=1e-6)
                verified.extend(indices)
            assert sorted(verified) == sorted(support)
        if seen != set(details) or stream.read(1):
            raise ValueError('Unexpected archive contents')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--roster', type=Path, default=ROOT/'review/three-roster')
    parser.add_argument('--output', type=Path, default=ROOT/'build/three-roster-native',
                        help='fresh directory receiving the native archives')
    args = parser.parse_args()
    out = args.output.resolve()
    if out.exists():
        raise FileExistsError(f'Choose a fresh output directory: {out}')
    out.parent.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(dir=out.parent) as temp:
        stage = Path(temp)/'work'
        details = prepare(stage,args.roster.resolve())
        parts = {k:v['part'] for k,v in details.items()}
        torsos = {k:v['torso'] for k,v in details.items()}
        cast = [(k,v['part'],v['form']) for k,v in details.items()]
        cook_dungeon_motion.main(stage,tuple(details),parts)
        cook_injury_anatomy.main(stage,cast,torsos)
        verify(stage,details)
        # Publish only validated products; temporary asset links are inputs.
        result = Path(temp)/'pack'
        result.mkdir()
        (stage/'dungeon').rename(result/'dungeon')
        (result/'combat').mkdir()
        (stage/'combat/anatomy.json').rename(result/'combat/anatomy.json')
        (result/'bindings.json').write_text(json.dumps(details,indent=1)+'\n')
        result.rename(out)
    print(f'{len(details)} remodeled actors verified in {out}')


if __name__ == '__main__':
    main()
