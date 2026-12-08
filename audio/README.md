# Sound design

The native dungeon uses the 48 kHz real-sample redesign for combat, enemies, interactions and ambience. Hands, contacts, threats and fixtures have world-space emitters. Six atmospheric beds and their distant architectural responses follow the eight districts' art studies. The glasshouse carries rain on panes, the caisson has a pressure valve, and the meridian galleries carry cable noise. [Sound catalogue and source recordings](../prototypes/sfx_redesign/README.md)

The native mixer decodes the Mecha Hack XR campaign music format (MOP1, 48 kHz stereo Opus) one 20 ms packet per active layer at a time. The dungeon score gives each floor a stereo exploration loop paired with its existing acoustic bed. It shifts for open sky, refuges, combat and gravity wells. Low health adds a separate layer. Window breaches, mimic reveals, doubles and confirmed trap contact trigger short musical accents alongside the world-space effects. [Soundstage recipes, credits and listening reel](soundstage/README.md)

The stereo rhythm soundtrack uses recordings from the Vesper Suno playlist. Its beat charts follow the provider timings through Intro, Advancing and Combat. The adaptive dungeon score yields when rhythm playback is active. [Vesper on Suno](https://suno.com/playlist/912bca2d-86a3-41f9-abdf-042423700aad)

[Listen to the 33-second rehearsal](../review/dungeon-sfx.flac). At 0:00, follow stone steps into a pack and phial interaction. At 0:07, listen for the bridle hound and sabre exchange. At 0:16, the Widow’s Oculus signals a volley, followed by an interception and pistol return. At 0:22, the gate, lift and thunder play over the conservatory. This mono edit demonstrates cue identity and timing. In the headset, the same PCM receives head-tracked binaural placement.

## Banks and playback

- **Enemies and weapons.** Study alerts and attacks, special encounters, weapon actions, ammunition reports, confirmed contacts, and six rhythm-combat timing cues (`rhythm_melee_on_beat`, `rhythm_melee_off_beat`, `rhythm_melee_miss`, `rhythm_gunshot_on_beat`, `rhythm_gunshot_off_beat`, `rhythm_gunshot_miss`) have dedicated 48 kHz mono cues. The legacy combat index supplies additional actor and weapon events. [Combat redesign](../prototypes/sfx_redesign/combat_weapons/manifest.json) · [Enemy redesign](../prototypes/sfx_redesign/enemies_and_horror/manifest.json) · [Legacy event index](combat/index.json)
- **Items and player.** Each inventory prop has a pickup and floor impact. Footfall material follows the floor under the player, with three variations per surface. Lamp switches, holsters and the shoulder sack emit at the interacting hand. [Foley bank and sources](foley/README.md)
- **Environment.** Each study has an eight-second looping bed. A distant architectural response first sounds after four to eight seconds, then repeats after intervals of 13–27 seconds. The pump cage, thresholds, final arch and first flash of a storm trigger separate effects. [District cues and recordings](../prototypes/sfx_redesign/environments_and_studies/manifest.json)

The native OpenXR hosts use Mecha Hack XR’s 48 kHz spatial renderer and measured KEMAR head-related transfer functions. Up to 24 positional voices share a priority budget. Footsteps yield to alerts and confirmed counters. District beds crossfade over 120 ms. A foreground cue briefly lowers the diffuse bus by up to 5 dB so players can locate the onset in stereo. The room level recovers smoothly over about 0.3 seconds after the quarter-second hold. Chamber changes clear voices in the old coordinate frame, and pause or tracking loss suspends playback.

Dungeon play triggers awareness, travel, impact and defeat, plus tracked weapon and inventory actions. Resident attacks also trigger tells, releases, guards, interceptions and ripostes. The listening rehearsal includes these authored exchanges.

The mixer predecodes the 102 redesigned effects and the legacy banks as 48 kHz mono floats. The desktop and Quest packager includes the four redesign manifests, their per-cue source records, the master recording credits, and the Conner impulse-response license with the existing audio notices. [Master credits](../prototypes/sfx_redesign/sources/CREDITS.json) · [Impulse-response license](foley/sources/LICENSE-Conner.txt)

Rebuild the shipped banks from archived sources with `python3 tools/build_combat_sfx.py` and `python3 tools/build_dungeon_foley.py`. Rebuild the OpenGameArt CC0 melee, firearm, and rhythm-combat cues plus their 48 kHz listening showcase reel with `uv run tools/build_combat_weapons_sfx.py --sources /tmp/vesper_oga_cc0` ([Weapon and rhythm showcase reel](../review/weapon-rhythm-sfx.flac)), and rebuild all 110 enemy/horror cues (68 per-PSX-enemy alert/attack cues for all 34 PSX denizens + 18 archetype death/stagger cues + 24 Night Study/Mimic/Doppelganger/anatomy cues) strictly from the 7 curated pure-CC0 OpenGameArt monster/ghost packs (`monster-snarls`, `monster-sound-effects-2`, `monster-sound-effects-pack`, `ghost`, `monster-sound-pack-volume-1`, `ghost-monster-voice-moaning-growling`, `monster-or-beast-sounds`; `guttural-vocals` was excluded as non-CC0 CC-BY/GPL) using pure NumPy/SciPy algorithmic DSP with `uv run tools/build_psx_enemy_sfx.py --sources /tmp/vesper_oga_cc0_curated` ([PSX enemy roster showcase reel](../review/psx-enemy-roster-sfx.flac) · [Enemy and combat showcase reel](../review/enemy-combat-sfx.flac)). All scripts use NumPy, SciPy, and FFmpeg; raw CC0 downloads remain outside Git while full provenance is recorded in `prototypes/sfx_redesign/sources/CREDITS.json`. Rebuild the dungeon listening reel with `python3 tools/render_sfx_review.py` (NumPy and FFmpeg).

## Sound references

The Souls games informed the space around each challenge and the contrast between a firm guard and a ringing counter. Silent Hill informed the use of familiar machinery heard at unfamiliar speeds. Legend of Grimrock informed the distinct heel, toe and material response that lets a player hear the change from stone to a bridge. The Vesper cues use cuts of real instruments, animal calls, human breathing, impacts and environmental recordings. The crossbow combines a nutshell closure, a plucked string and feather movement. The relic binds bowed violin to a glass tap and an owl hiss. The listening reel places a buried bell under the opening steps and conservatory glass behind the lift. A second reel pairs each bed and architectural response, with six seconds per district in floor order. [Eight district soundscapes](../review/district-soundscapes.flac)

## Last Round

The ward clock uses a continuous outdoor peal. The short interaction bell uses a single recorded strike. The Warden warning repeats that strike with a louder second contact, played six percent faster to distinguish it from the clock. All three edits are mono.

| File | Heard as | Length |
| --- | --- | --- |
| `ward_bell.wav` | Close interaction strike | 4.0 s |
| `ward_clock.ogg` | Distant clock with the original strike spacing | 11.7 s |
| `warden_warning.ogg` | Two warning strokes | 4.9 s |

The clock excerpt begins at 17.000 seconds in Joseph Sardin’s CC0 field recording, original filename `0830.wav`, SHA-256 `29d96e7605e756daf975119ffc05992e2a3d1db80117bf8e2d27c3f0858483b5`. The stereo 48 kHz excerpt is archived losslessly in `sources/church-bell-sardin.flac`. [1 church bell — BigSoundBank](https://bigsoundbank.com/1-church-bell-s0830.html)

The interaction and warning strokes use kgeshev’s CC0 church bell. The archived `sources/church-bell-kgeshev.mp3` is the publisher’s high-quality preview, SHA-256 `cad92c88133bcb8ca5c3680070a0a6d269ee4d1e7f6a7921c4dee6233eef723b`. Its recorded attack and decay supply the full sound of both cues. [Church bell — Freesound](https://freesound.org/people/kgeshev/sounds/378799/)

Rebuild the three cues offline with `python3 audio/make_toll.py` using FFmpeg and NumPy.

## City Hub soundscape

The gothic City Hub uses a dedicated 48 kHz mono seamless ambient bed and paired architectural response, matched in peak/RMS loudness (`-13.80 dBFS` peak, `-27.03 dBFS` RMS) and dark-gothic EQ to `bed_01_caisson`–`bed_06_carbon`:

| File | Heard as | Length | Peak / RMS |
| --- | --- | --- | --- |
| `foley/bed_city_streets.wav` | Seamless nocturnal city streets bed (low alley wind, hollow masonry draft, distant cathedral-belfry undertones, subtle wrought-iron lamp resonance, damp gutter air) | 8.0 s | `-13.8 dBFS` / `-27.0 dBFS` |
| `foley/arch_city_belfry.wav` | Periodic distant cathedral belfry resonance and wrought-iron streetlamp wind-creak (`13–27 s` interval) | 3.9 s | `-3.2 dBFS` / `-17.9 dBFS` |

`DungeonMixer` layers `bed_city_streets.wav` dynamically with the active city `OutdoorWeather`: crisp nocturnal street/belfry ambience in `MoonlitNight`, hushed low-pass-veiled misty wind in `MistyDay`, and layered `bed_03_orchard` rain plus `storm_thunder_crack` strikes in `RainyStorm`.

Both cues are generated deterministically from the archived CC0 field recordings in `audio/foley/sources/` (`wind.flac`, `flue.flac`, `drips.flac`, `gate_metal.flac`, `bowed_string.flac`, `yard_ir.flac`, `vault_ir.flac` — see [Foley sources and licenses](foley/sources/README.md)) and `audio/sources/` (`church-bell-sardin.flac`, `church-bell-kgeshev.mp3`). Rebuild offline with `python3 audio/make_city_ambience.py` using FFmpeg and NumPy.
