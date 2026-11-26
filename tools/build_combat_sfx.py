#!/usr/bin/env python3
"""Render the Vesper combat bank from archived close-miked Foley and modal layers."""
import argparse
import hashlib
import json
from pathlib import Path
import wave

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'audio/combat'
RATE = 32000
TAU = 2 * np.pi
# Keys are basenames of the checked-in Mecha Hack XR authoring recordings.
RECORDINGS = {
    'kaiju-audio-prototype/sources/arthropod': 'voice-0 flutter-0 closure-0',
    'kaiju-audio-prototype/sources/stalker': 'throat snort hiss0 jaw0 saliva pane0 claw0',
    'kaiju-audio-prototype/sources/motion': 'gravel-1 mud-steps-01 boots-leather-jump-01 arrow-feathers-01 quiver-leather-squeeze-02 stroke-1',
    'weapon-audio-prototype/recordings/reports': 'range-1 cannon-1 sweep-1 draw-1 hammer-1',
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
# Voice, moving/contact material, resonant body frequency, foot contact spacings.
BODY = {
    'jaw': ('throat', 'mud-steps-01', 95, (0, .082)),
    'shell': ('closure-0', 'jaw0', 480, (0, .037, .095)),
    'wing': ('voice-0', 'flutter-0', 690, (0, .077)),
    'brine': ('saliva', 'stroke-1', 158, (0,)),
    'glass': ('pane0', 'draw-1', 780, (0, .105)),
    'iron': ('claw0', 'clank1', 186, (0, .065)),
    'veil': ('hiss0', 'arrow-feathers-01', 325, (0,)),
    'boot': ('snort', 'boots-leather-jump-01', 128, (0,)),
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
        seed = int.from_bytes(hashlib.blake2s(key.encode(), digest_size=8).digest(), 'little')
        self.rng = np.random.default_rng(seed)
        self.data = np.zeros(round(length * RATE))
        self.pitch = self.rng.uniform(.85, 1.15)

    def place(self, sound, at, gain):
        start = round(at * RATE)
        n = min(len(self.data) - start, len(sound))
        if n > 1:
            self.data[start:start + n] += sound[:n] * gain

    def foley(self, stem, at, duration, speed, gain):
        pcm = self.stems[stem]
        n = min(round(duration * RATE), int(len(pcm) / speed))
        if n < 2:
            return
        samples = np.interp(np.arange(n) * speed, np.arange(len(pcm)), pcm)
        # Preserve recorded dynamics within the cut. Taper both edit points.
        samples /= max(.001, np.max(np.abs(samples)))
        ramps = np.arange(n) / RATE
        samples *= np.minimum(1, ramps / .001) * np.minimum(1, ramps[::-1] / .014)
        self.place(samples, at, gain)

    def ring(self, at, duration, hz, gain, ratios=(1, 1.53, 2.73), slide=0):
        t = np.arange(round(duration * RATE)) / RATE
        x = t / duration
        # Linearly varying instantaneous frequency; resonances die faster higher up.
        phase = TAU * hz * (t + slide * t * x / 2)
        sound = sum(np.sin(r * phase) * np.exp(-(3.3 + r * .32) * x) / r
                    for r in ratios) * np.minimum(1, t / .003)
        self.place(sound, at, gain)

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


def enemy_phrase(c, family, event):
    voice, foot, pitch, contacts = BODY[family]
    pitch *= c.pitch
    if event == 'alert':
        # A two-syllable call leaves silence between the intake and answer.
        gap = c.rng.uniform(.10, .19)
        c.foley(voice, 0, gap * .85, c.pitch * 1.13, .48)
        c.foley(voice, gap, .40, c.pitch * .82, .84)
        c.ring(gap, .31, pitch, .14, slide=.28)
    elif event == 'step':
        for i, at in enumerate(contacts):
            c.foley(foot, at, .19, c.pitch * (1 + i * .13), .95 / (1 + i))
        c.ring(0, .095, pitch * .52, .12)
    elif event == 'retreat':
        c.foley(foot, 0, .13, 1.33, .85)
        c.foley(foot, .11, .15, 1.57, .50)
        c.foley(voice, .06, .17, 1.4, .28)
    elif event == 'hit':
        c.foley('hammer-1' if family in ('glass','iron') else 'jaw0', 0, .10, 1.30, .7)
        c.foley(voice, .012, .19, 1.37, .63)
    elif event == 'stagger':
        c.foley(foot, 0, .20, .81, .65)
        c.foley(voice, .055, .23, .9, .55)
        c.foley('closure-0', .16, .09, .8, .4)
        c.ring(.015, .30, pitch * .85, .22, slide=-.48)
    elif event == 'death':
        c.foley(voice, 0, .43, .68, .85)
        c.foley(foot, .26, .23, .72, .7)
        c.foley(foot, .40, .15, .86, .22)
        c.ring(.25, .28, pitch * .53, .26, slide=-.32)


def enemy_attack(c, motion, tell):
    if tell:
        # Distinct contour for what the player must physically do (block, dodge, catch).
        if motion == 'volley':
            for i, at in enumerate([0, .092, .185]):
                c.ring(at, .12, 440 * 1.18 ** i, .46)
            c.foley('arrow-feathers-01', 0, .27, .72, .4)
        elif motion == 'tackle':
            c.foley('snort', 0, .18, .85, .8)
            c.foley('gravel-1', .16, .16, .70, .56)
            c.ring(.12, .17, 102, .49, slide=-.3)
        else:
            c.foley('draw-1', 0, .23, .75, .8)
            c.ring(.13, .15, 460, .19, slide=.22)
        return
    choices = {'volley': ('flutter-0', 460), 'tackle': ('gravel-1', 83),
               'crush': ('hammer-1', 103), 'thrust': ('draw-1', 590),
               'sweep': ('sweep-1', 210)}
    source, pitch = choices[motion]
    c.foley(source, 0, .25, .94, .88)
    c.ring(0, .20, pitch, .32, slide=-.56)


def player_attack(c, family, mass):
    pitch = c.pitch / max(.75, (mass / 2) ** .18)
    if family in ('rifle', 'pistol'):
        c.foley('range-1', .002, .17, pitch, .95)
        if family == 'rifle':
            c.foley('cannon-1', .010, .27, .86 * pitch, .52)
        c.ring(.006, .14, pitch * (103 if family == 'rifle' else 150), .32, slide=-.4)
        c.foley('rattle1', c.rng.uniform(.040, .085), .12, pitch * 1.14, .28)
    elif family == 'crossbow':
        c.foley('closure-0', 0, .07, .86 * pitch, .82)
        c.ring(.004, .20, pitch * 202, .45, (1, 2, 3, 4.02), -.24)
        c.foley('arrow-feathers-01', .017, .18, pitch * 1.26, .58)
    elif family == 'relic':
        c.foley('pane0', 0, .085, pitch, .62)
        c.ring(0, .29, pitch * 350, .52, slide=.61)
        c.ring(.049, .21, pitch * 525, .29, slide=-.27)
    else:
        # Strike is the tracked acceleration through air; contact plays a separate cue.
        c.foley('sweep-1', 0, .24, pitch, .82)
        choices = {'point': ('draw-1', .031, .34), 'long_point': ('arrow-feathers-01', .02, .42),
                   'long_edge': ('sweep-1', .046, .64), 'edge': ('draw-1', .040, .38),
                   'hook': ('claw0', .032, .3), 'hammer': ('quiver-leather-squeeze-02', .021, .48),
                   'knuckle': ('boots-leather-jump-01', .025, .27),
                   'shield': ('quiver-leather-squeeze-02', 0, .52),
                   'pendulum': ('rattle1', .014, .64)}
        stem, at, gain = choices[family]
        c.foley(stem, at, .19, pitch, gain)
        c.ring(.023, .17, 132 * pitch, .095, (1, 1.67), -.3)


def feedback(c, action):
    # Confirmed contacts are short, with separate pitches and rhythms for openings and returns.
    if action in ('guard','hit','counter'):
        stem, freq = {'guard': ('clank1', 510), 'hit': ('hammer-1', 142),
                      'counter': ('hammer-1', 650)}[action]
        c.foley(stem, 0, .20, 1, .84)
        c.ring(.002, .20, freq, .32)
        if action == 'counter':
            c.ring(.068, .17, freq * 1.52, .31)
    elif action in ('open','intercept','riposte','weakpoint'):
        pitches = {'open': (440, 660, 880), 'intercept': (940, 730),
                   'riposte': (720, 1140), 'weakpoint': (1200, 680, 390)}[action]
        c.foley('pane0' if action != 'riposte' else 'sweep-1', 0, .16, 1.14, .58)
        for i, hz in enumerate(pitches):
            c.ring(.041 * i, .17, hz, .34, (1, 2.40), -.15 if action == 'weakpoint' else .06)
    elif action == 'rearm':
        c.foley('rattle1', 0, .085, 1.24, .6)
        c.foley('clank1', .088, .095, 1.48, .76)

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
    rendered = {}

    def render(key, duration, peak, fn, *args):
        if key not in rendered:
            cue = Cue(key, duration, stems)
            fn(cue, *args)
            rendered[key] = cue.write(peak)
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
