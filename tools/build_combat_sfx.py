#!/usr/bin/env python3
"""Render the Vesper combat bank from archived close-miked field and Foley recordings."""
import argparse
import hashlib
import json
from pathlib import Path
import wave

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'audio/combat'
RATE = 32000

# Keys are basenames of the checked-in Mecha Hack XR authoring recordings.
RECORDINGS = {
    'kaiju-audio-prototype/sources/arthropod': 'voice-0 flutter-0 closure-0',
    'kaiju-audio-prototype/sources/stalker': 'throat snort hiss0 jaw0 saliva pane0 claw0',
    'kaiju-audio-prototype/sources/motion': 'gravel-1 mud-steps-01 boots-leather-jump-01 arrow-feathers-01 quiver-leather-squeeze-02 stroke-1',
    'weapon-audio-prototype/recordings/reports': 'range-1 range-2 range-3 cannon-1 cannon-2 cannon-3 sweep-1 sweep-2 sweep-3 draw-1 draw-2 draw-3 hammer-1 hammer-2',
    'combat-foley': 'clank1 rattle1',
}

# A family describes the principal physical emitter, irrespective of combat role.
CAST = {
    'jaw': 'bridle_hound candle_ewe hearth_chimera knuckle_pilgrim pallbearer_sow processional_hart siphon_courser triptych_lynx',
    'shell': 'clockglass_widow cradle_widow hearse_crab margin_mantis reliquary_snail sacristy_terrapin sexton_scorpion sluice_beetle vault_louse votive_flea',
    'wing': 'catafalque_kite chasuble_ray obol_wasp pall_crane peal_bat window_moth',
    'brine': 'ambulance_star choir_clam cistern_cantor cistern_diver font_hydra lantern_garpike rosary_asp tide_chorister undertow_usher',
    'glass': 'glass_lecturer lamp_medusa last_visitor mirrorgraft marrow_parasol widows_oculus',
    'iron': 'flue_keeper grave_shingle incense_train latch_bailiff mortuary_bellows pulpit_runner quay_knocker shutter_saint tithe_weight warden wheel_penitent',
    'veil': 'choir_twin hem_threader night_cartographer organ_votary salter_of_names scarlet_almoner thorn_abbess velum_dancer vesper_astronomer',
    'boot': 'carrion_chandler ink_surgeon last_archivist marrow_notary ossuary_surrogate urn_groom vestry_porter wax_arbitrator',
}
# Voice, moving/contact material, foot contact spacings.
BODY = {
    'jaw': ('throat', 'mud-steps-01', (0, .082)),
    'shell': ('closure-0', 'jaw0', (0, .037, .095)),
    'wing': ('voice-0', 'flutter-0', (0, .077)),
    'brine': ('saliva', 'stroke-1', (0,)),
    'glass': ('pane0', 'draw-1', (0, .105)),
    'iron': ('claw0', 'clank1', (0, .065)),
    'veil': ('hiss0', 'arrow-feathers-01', (0,)),
    'boot': ('snort', 'boots-leather-jump-01', (0,)),
}

def import_foley(mecha):
    """Optional source refresh from a Mecha Hack XR checkout, using its licensed cuts."""
    import subprocess
    samples = {}
    for folder, names in RECORDINGS.items():
        for name in names.split():
            source = mecha / 'art/mecha' / folder / (name + '.wav')
            raw = subprocess.check_output(['ffmpeg', '-nostdin', '-v', 'error', '-i', str(source),
                                           '-ar', str(RATE), '-ac', '1', '-f', 's16le', '-'])
            pcm = np.frombuffer(raw, dtype='<i2').astype(float)
            # Keep a short dry excerpt, including the first real attack. Discard field preroll.
            start = max(0, np.flatnonzero(abs(pcm) > abs(pcm).max() * .08)[0] - 64)
            samples[name] = np.rint(pcm[start:start + RATE]).clip(-32768, 32767).astype('<i2')
    np.savez_compressed(OUT / 'foley.npz', **samples)


class Cue:
    def __init__(self, key, length, stems):
        self.key = key
        self.stems = stems
        self.sources = set()
        seed = int.from_bytes(hashlib.blake2s(key.encode(), digest_size=8).digest(), 'little')
        self.rng = np.random.default_rng(seed)
        self.data = np.zeros(round(length * RATE))
        self.pitch = self.rng.uniform(.85, 1.15)

    def place(self, sound, at, gain):
        start = round(at * RATE)
        n = min(len(self.data) - start, len(sound))
        if n > 1:
            self.data[start:start + n] += sound[:n] * gain

    def foley(self, stem, at, duration, speed, gain, offset=0):
        self.sources.add(stem)
        pcm = self.stems[stem][round(offset*RATE):]
        n = min(round(duration * RATE), int(len(pcm) / speed))
        if n < 2:
            return
        samples = np.interp(np.arange(n) * speed, np.arange(len(pcm)), pcm)
        # Preserve recorded dynamics within the cut. Taper both edit points.
        samples /= max(.001, np.max(np.abs(samples)))
        ramps = np.arange(n) / RATE
        samples *= np.minimum(1, ramps / .001) * np.minimum(1, ramps[::-1] / .014)
        self.place(samples, at, gain)

    def write(self, peak):
        samples = self.data
        samples -= np.mean(samples)
        t = np.arange(len(samples)) / RATE
        samples *= np.minimum(1, t / .001) * np.minimum(1, t[::-1] / .012)
        level = np.abs(samples).max()
        if not np.isfinite(level) or level < .001:
            raise ValueError(f'Bad mix {self.key}')
        pcm = np.rint(samples * (32767 * peak / level)).astype('<i2')
        path = OUT / (self.key + '.wav')
        path.parent.mkdir(exist_ok=True, parents=True)
        with wave.open(str(path), 'wb') as output:
            output.setparams((1, 2, RATE, 0, 'NONE', 'not compressed'))
            output.writeframes(pcm.tobytes())
        return path.relative_to(ROOT).as_posix()


# An alert exposes the physical cause of the voice before it peaks. The
# second contact is placed relative to an actor's intake, so creatures with
# the same skeleton can answer at different times without changing tell frames.
ALERT_CONTACT = {
    'jaw': ('quiver-leather-squeeze-02', .56, .019, 'saliva', .91),
    'shell': ('closure-0', 1.29, .039, 'claw0', 1.40),
    'wing': ('flutter-0', .82, .052, 'flutter-0', 1.31),
    'brine': ('stroke-1', .55, .072, 'saliva', .63),
    'glass': ('pane0', 1.57, .041, 'clank1', 1.48),
    'iron': ('rattle1', .65, .057, 'clank1', .77),
    'veil': ('arrow-feathers-01', .68, .082, 'hiss0', 1.15),
    'boot': ('quiver-leather-squeeze-02', .79, .056, 'boots-leather-jump-01', .89),
}


def enemy_phrase(c, family, event):
    voice, foot, contacts = BODY[family]
    # Fold the recording at a different point in its physical gesture for
    # each anatomy. The individual alert retains its own seeded vocal pitch.
    if event == 'alert':
        gap = c.rng.uniform(.10, .19)
        first, rate, delay, answer, release = ALERT_CONTACT[family]
        c.foley(first, 0, gap*.72, rate*c.pitch, .58)
        c.foley(voice, .012, gap*.73, c.pitch*1.08, .51)
        c.foley(voice, gap, .42, c.pitch*.77, .86, .011)
        c.foley(answer, gap+delay, .21, release*c.pitch, .45)
    elif event == 'step':
        for i, at in enumerate(contacts):
            c.foley(foot, at, .22, c.pitch*(.93+i*.13), .95/(1+i))
        c.foley('gravel-1' if family in ('iron','boot','jaw') else voice,
                .047, .14, .71, .16, .028)
    elif event == 'retreat':
        c.foley(foot, 0, .14, 1.23, .85)
        c.foley(voice, .044, .19, 1.17, .35, .032)
        c.foley(foot, .129, .15, 1.44, .51, .016)
    elif event == 'hit':
        c.foley('hammer-1' if family in ('glass','iron') else 'jaw0', 0, .11, 1.23, .73)
        c.foley(voice, .018, .20, 1.24, .68)
        c.foley(foot, .052, .11, .77, .19, .012)
    elif event == 'stagger':
        c.foley(foot, 0, .22, .73, .69)
        c.foley(voice, .046, .26, .86, .62)
        c.foley('closure-0', .175, .12, .72, .42)
    elif event == 'death':
        c.foley(voice, 0, .46, .61, .87)
        c.foley('quiver-leather-squeeze-02', .097, .22, .72, .26)
        c.foley(foot, .251, .27, .66, .68)
        c.foley(foot, .416, .15, .85, .26, .045)


def enemy_attack(c, motion, tell):
    if tell:
        if motion == 'volley':
            # Three successively tighter window taps cue an interception.
            for at, speed in [(0,.78),(.092,.97),(.185,1.20)]:
                c.foley('pane0', at, .115, speed, .64)
            c.foley('arrow-feathers-01', .009, .26, .64, .38)
        elif motion == 'tackle':
            c.foley('snort', 0, .185, .76, .87)
            c.foley('gravel-1', .154, .161, .63, .73)
        else:
            c.foley('draw-1', 0, .24, .68, .85)
            c.foley('claw0', .113, .195, 1.18, .48, .023)
        return
    parts = {'volley': ('flutter-0','arrow-feathers-01'), 'tackle': ('gravel-1','boots-leather-jump-01'),
             'crush': ('hammer-1','clank1'), 'thrust': ('draw-1','claw0'), 'sweep': ('sweep-1','rattle1')}
    material, tail = parts[motion]
    c.foley(material, 0, .255, .92, .88)
    c.foley(tail, .045, .206, .74, .40)


def player_attack(c, family, mass):
    speed = c.pitch / max(.75, (mass/2)**.18)
    if family in ('rifle','pistol'):
        report = int(c.rng.integers(1,4))
        c.foley(f'range-{report}', 0, .19, speed, 1.)
        if family == 'rifle':
            c.foley(f'cannon-{report}', .011, .28, .79*speed, .54)
        c.foley('rattle1', c.rng.uniform(.04,.085), .12, speed*1.13, .30)
        c.foley('quiver-leather-squeeze-02', .086, .14, speed*.72, .24)
    elif family == 'crossbow':
        c.foley('closure-0', 0, .081, .83*speed, .86)
        c.foley('plucked_string', .004, .26, 1.35*speed, .72)
        c.foley('arrow-feathers-01', .023, .19, 1.29*speed, .66)
        c.foley('rattle1', .087, .12, .61*speed, .18)
    elif family == 'relic':
        c.foley('pane0', 0, .16, .84*speed, .74)
        c.foley('bowed_string', .016, .26, 1.12*speed, .68, .025)
        c.foley('hiss0', .084, .20, .75*speed, .45)
    else:
        swing = int(c.rng.integers(1,4))
        c.foley(f'sweep-{swing}', 0, .25, speed, .82)
        parts = {'point': ('draw-1', .031, .40), 'long_point': ('arrow-feathers-01', .02, .49),
                 'long_edge': ('sweep-1', .052, .58), 'edge': ('draw-1', .038, .45),
                 'hook': ('claw0', .032, .39), 'hammer': ('quiver-leather-squeeze-02', .02, .56),
                 'knuckle': ('boots-leather-jump-01', .025, .38), 'shield': ('quiver-leather-squeeze-02', 0, .61),
                 'pendulum': ('rattle1', .014, .68)}
        stem, at, gain = parts[family]
        if stem=='draw-1':
            stem=f'draw-{swing}'
        c.foley(stem, at, .19, speed, gain)
        fittings = 'rattle1' if family in ('hook','pendulum','shield') else 'quiver-leather-squeeze-02'
        c.foley(fittings, .067+min(mass,6)*.012, .15, speed*.69, .36)


def feedback(c, action):
    if action in ('guard','hit','counter'):
        strike = 'hammer-1' if action=='hit' else 'clank1'
        c.foley(strike, 0, .22, .88, .94)
        if action=='counter':
            c.foley('hammer-1', .071, .19, 1.45, .63)
            c.foley('quiver-leather-squeeze-02', .026, .11, .63, .26)
        elif action=='guard':
            c.foley('draw-1', .017, .15, .70, .34)
            c.foley('rattle1', .091, .11, .83, .25)
        else:
            c.foley('mud-steps-01', .021, .16, .66, .47)
    elif action in ('open','intercept','riposte','weakpoint'):
        speeds = {'open': (.71,.95,1.23), 'intercept': (1.25,.85),
                  'riposte': (.80,1.24), 'weakpoint': (1.39,.94,.63)}
        c.foley('pane0' if action!='riposte' else 'sweep-1', 0, .17, 1.12, .67)
        for i,speed in enumerate(speeds[action]):
            c.foley('clank1' if action in ('open','riposte') else 'pane0',
                    .046*i, .16, speed, .53)
    elif action=='rearm':
        c.foley('rattle1', 0, .103, 1.12, .71)
        c.foley('clank1', .098, .14, 1.39, .83)


# Bind to existing event arrays. Their own frame and socket remain authoritative.
BINDINGS = {
    'enemyFx': {'tell_guard': 'tell', 'tell_dodge': 'tell', 'tell_volley': 'tell',
                'melee_arc': 'attack', 'tackle_dust': 'attack', 'weapon_release': 'attack',
                'dodge_wake': 'retreat', 'stagger_break': 'stagger', 'counter_open': 'open'},
    'enemyCounterFx': {'tell_guard': 'counter_tell', 'tell_volley': 'counter_tell', 'tell_dodge': 'counter_tell',
                       'melee_arc': 'counter', 'tackle_dust': 'counter', 'weapon_release': 'counter'},
    'playerOn': {'stroke_qualified': 'swing', 'block_confirmed': 'guard',
                 'counter_hit': 'counter', 'bolt_caught': 'intercept'},
    'playerFrameAction': {'fire': 'fire', 'rearm': 'rearm', 'riposte': 'riposte'},
    'impact': {'confirmed_contact': 'hit', 'confirmed_weakpoint': 'weakpoint'},
}

def build():
    actors = json.loads((ROOT / 'combat/attacks.json').read_text())['actors']
    weapons = json.loads((ROOT / 'combat/player-weapons.json').read_text())['weapons']
    weights = json.loads((ROOT / 'combat/balance.json').read_text())['weapons']
    family_of = {name: family for family, names in CAST.items() for name in names.split()}
    if family_of.keys() != actors.keys() or sum(len(x.split()) for x in CAST.values()) != len(actors):
        raise ValueError(f'Check enemy sound casting: {family_of.keys() ^ actors.keys()}')
    with np.load(OUT / 'foley.npz') as archive:
        stems = {name: archive[name].astype(float) / 32768 for name in archive.files}
    # These two newly sourced instruments share the lossless foley masters.
    from build_dungeon_foley import recording
    for instrument in ('bowed_string','plucked_string'):
        stems[instrument] = recording(instrument)
    rendered = {}
    sources = {}

    def render(key, duration, peak, fn, *args):
        if key not in rendered:
            cue = Cue(key, duration, stems)
            fn(cue, *args)
            rendered[key] = cue.write(peak)
            sources[key] = sorted(cue.sources)
        return rendered[key]

    def shared(action):
        return render(f'contact/{action}', .29, .68, feedback, action)

    enemies = {}
    for name, actor in actors.items():
        body = family_of[name]
        events = {}
        for event, duration, peak in [('alert', .60, .64), ('step', .30, .43), ('hit', .23, .66),
                                      ('retreat', .30, .52), ('stagger', .36, .65), ('death', .59, .67)]:
            tag = name if event == 'alert' else body
            events[event] = render(f'enemy/{tag}-{event}', duration, peak, enemy_phrase, body, event)
        motion = actor['attack']['clip'].removeprefix('attack_')
        warning = 'guard' if motion in ('sweep','thrust','crush') else motion
        events['tell'] = render(f'enemy/tell-{warning}', .32, .73, enemy_attack, motion, True)
        events['attack'] = render(f'enemy/attack-{motion}', .28, .66, enemy_attack, motion, False)
        active_fx = actor['counter']['events'][-1]['fx']
        counter_motion = {'tackle_dust':'tackle', 'weapon_release':'volley',
                          'melee_arc':motion if motion in ('thrust','sweep','crush') else 'sweep'}[active_fx]
        events['counter'] = render(f'enemy/attack-{counter_motion}', .28, .66, enemy_attack, counter_motion, False)
        counter_fx = actor['counter']['events'][0]['fx']
        warning = {'tell_guard':'guard', 'tell_dodge':'tackle', 'tell_volley':'volley'}[counter_fx]
        events['counter_tell'] = render(f'enemy/tell-{warning}', .32, .73, enemy_attack, warning, True)
        events['open'] = shared('open')
        enemies[name] = events

    equipment = {}
    for name, weapon in weapons.items():
        ranged = weapon['role'] == 'ranged'
        family = weapon['family'] if ranged else weapon['technique']['stroke']
        key = 'fire' if ranged else 'swing'
        events = {key: render(f'weapon/{name}-{key}', .32, .77 if ranged else .54,
                              player_attack, family, weights[name]['weightKg'])}
        for action in (('hit','intercept','riposte','weakpoint','rearm') if ranged else
                       ('hit','guard','counter','weakpoint')):
            events[action] = shared(action)
        equipment[name] = events

    # Fail the cook when a new animation event appears until it has an explicit sound mapping.
    for name, actor in actors.items():
        for action in ('attack','counter','movement','stagger'):
            for e in actor[action]['events']:
                event = BINDINGS['enemyFx'][e['fx']]
                if action == 'counter':
                    event = BINDINGS['enemyCounterFx'].get(e['fx'], event)
                assert event in enemies[name] and 'frame' in e and 'socket' in e
    for name, weapon in weapons.items():
        for action, data in weapon['actions'].items():
            for e in data['events']:
                key = BINDINGS['playerFrameAction'][action] if e['on'] == 'clip_frame' else BINDINGS['playerOn'][e['on']]
                assert key in equipment[name] and 'socket' in e
                if e['on'] == 'clip_frame':
                    assert isinstance(e['frame'], int)
    (OUT / 'cue-sources.json').write_text(json.dumps(sources, indent=2, sort_keys=True)+'\n')
    index = {'version': 1, 'sampleRate': RATE, 'bindings': BINDINGS, 'enemies': enemies, 'weapons': equipment}
    (OUT / 'index.json').write_text(json.dumps(index, indent=2) + '\n')
    print(f'{len(rendered)} combat WAVs for {len(enemies)} enemies and {len(equipment)} weapons')

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--import-foley', type=Path, metavar='MECHA_CHECKOUT')
    options = parser.parse_args()
    if options.import_foley:
        import_foley(options.import_foley)
    build()
