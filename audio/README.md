# Sound design

The dungeon uses close, dry contact sounds for the hands and lets the headset mix locate movement, threats and weather in the room. Eight district beds sit beneath those spatial cues. A second, diffuse layer carries distant architecture during quieter exploration. A greenhouse sounds like rain on panes. The pumpworks has a running boiler and embers. The viaduct opens into wind.

[Listen to the 33-second rehearsal](../review/dungeon-sfx.flac). At 0:00, follow stone steps into a pack and phial interaction. At 0:07, listen for the bridle hound and sabre exchange. At 0:16, the Widow’s Oculus signals a volley, followed by an interception and pistol return. At 0:22, the gate, lift and thunder play over the conservatory. This mono edit demonstrates cue identity and timing. In the headset, the same PCM receives head-tracked binaural placement.

## Banks and playback

- **Enemies and weapons.** Every enemy has its own alert and every weapon its own qualified swing or release. Other contacts share samples according to anatomy, mechanism or combat meaning. The index maps authored animation and confirmed-contact events to cues. [Combat bank](combat/README.md) · [Event index](combat/index.json)
- **Items and player.** Each inventory prop has a pickup and floor impact. Footfall material follows the floor under the player, with three variations per surface. Lamp switches, holsters and the shoulder sack emit at the interacting hand. [Foley bank and sources](foley/README.md)
- **Environment.** Each district has an eight-second looping bed. A distant bell, trolley, steam chest, pane, cistern, orrery, cable or vault responds independently. Its first sound arrives four to eight seconds into a district. A further 13–27 seconds of quiet separates successive responses. The pump cage, thresholds, final arch and first flash of a storm emit one-shots. Thunder begins with a distant rumble and builds after the flash.

The native OpenXR hosts use Mecha Hack XR’s 48 kHz spatial renderer and measured KEMAR head-related transfer functions. Up to 24 positional voices share a priority budget. Footsteps yield to alerts and confirmed counters. District beds crossfade over 120 ms. A foreground cue briefly lowers the diffuse bus by up to 5 dB so players can locate the onset in stereo. The room level recovers smoothly over about 0.3 seconds after the quarter-second hold. Chamber changes clear voices in the old coordinate frame, and pause or tracking loss suspends playback.

Dungeon play triggers awareness, travel, impact and defeat, plus tracked weapon and inventory actions. Resident attacks also trigger tells, releases, guards, interceptions and ripostes. The listening rehearsal includes these authored exchanges.

The mixer predecodes 262 bank clips and the dry bell as 48 kHz mono floats. Distributions using this mixer should carry the measured-filter notice from `Mecha-Hack-XR/data/hrtf/LICENSE.txt`, the JPLSpatial and libmysofa notices, and the recording credits in both bank directories.

Rebuild the shipped banks from archived sources with `python3 tools/build_combat_sfx.py` and `python3 tools/build_dungeon_foley.py`. Rebuild the listening reel with `python3 tools/render_sfx_review.py` (NumPy and FFmpeg).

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
