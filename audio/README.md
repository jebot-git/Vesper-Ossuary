# Sound design

The dungeon uses close, dry contact sounds for the hands and lets the headset mix locate movement, threats and weather in the room. The eight district beds sit beneath those spatial cues. A greenhouse sounds like rain on panes. The pumpworks has a running boiler and embers. The viaduct opens into wind.

[Listen to the 33-second rehearsal](../review/dungeon-sfx.flac). At 0:00, follow stone steps into a pack and phial interaction. At 0:07, listen for the bridle hound and sabre exchange. At 0:16, the Widow’s Oculus signals a volley, followed by an interception and pistol return. At 0:22, the gate, lift and thunder play over the conservatory. This mono edit demonstrates cue identity and timing. In the headset, the same PCM receives head-tracked binaural placement.

## Banks and playback

- **Enemies and weapons.** Every enemy has its own alert and every weapon its own qualified swing or release. Other contacts share samples according to anatomy, mechanism or combat meaning. The index maps authored animation and confirmed-contact events to cues. [Combat bank](combat/README.md) · [Event index](combat/index.json)
- **Items and player.** Each inventory prop has a pickup and floor impact. Footfall material follows the floor under the player, with three variations per surface. Lamp switches, holsters and the shoulder sack emit at the interacting hand. [Foley bank and sources](foley/README.md)
- **Environment.** Each district has an eight-second looping bed. The pump cage, thresholds, final arch and first flash of a storm emit one-shots. Thunder begins with a distant rumble and builds after the flash.

The native OpenXR hosts use Mecha Hack XR’s 48 kHz spatial renderer and measured KEMAR head-related transfer functions. Up to 24 positional voices share a priority budget. Footsteps yield to alerts and confirmed counters. District beds crossfade over 120 ms. Chamber changes clear voices in the old coordinate frame, and pause or tracking loss suspends playback.

Dungeon play currently triggers awareness, travel, impact and defeat, plus tracked weapon and inventory actions. The combat index also supplies tells, attack releases, guards, interceptions and ripostes for the authored encounters. The listening rehearsal includes these authored exchanges.

The 250 new clips and the existing dry bell occupy about 32.6 MiB as predecoded 48 kHz mono floats. Distributions using this mixer should carry the measured-filter notice from `Mecha-Hack-XR/data/hrtf/LICENSE.txt`, the JPLSpatial and libmysofa notices, and the recording credits in both bank directories.

Rebuild the shipped banks from archived sources with `python3 tools/build_combat_sfx.py` and `python3 tools/build_dungeon_foley.py`. Rebuild the listening reel with `python3 tools/render_sfx_review.py` (NumPy and FFmpeg).

## Last Round

The ward clock announces a shift in the empty infirmary. A more immediate pair of strokes warns the player that the Warden is near. Both cues are mono for positional playback. Attach the clock cue to the architecture and the warning to the enemy. The dry single bell suits short interactions. Play each as a one-shot with looping disabled.

| File | Use | Duration | Decoded sample peak | Source |
| --- | --- | ---: | ---: | --- |
| ward_clock.ogg | Fourteen pitched strikes and an indoor tail | 12.433 s | −3.7 dBFS | [Suno take A](https://suno.com/song/735fe92c-3138-4783-82ae-ed408052ac09) |
| warden_warning.ogg | Two bright strokes with a soft room tail | 13.225 s | −4.7 dBFS | [Suno take B](https://suno.com/song/aba150ae-b7af-460e-9ba3-164ddeacfafe) |
| ward_bell.wav | One dry, close bronze strike | 4.000 s | −3.7 dBFS | Original procedural sound in make_toll.py |

## Provenance and rebuild

Both Suno takes were generated together on 2026-11-26 with Sounds via MCP. The title was “Vesper Ossuary — Last Round” and the prompt was:

> One lonely, fractured bronze infirmary handbell toll in a tiny stone chapel, struck once by a soft felt clapper. Low mournful pitch, a faint upper rattle and a long dark natural decay. Isolated mono-friendly prop sound for an original gothic dungeon game. Silence before and after, no music, no voices.

The clip IDs are embedded in the take links above. Download the approved original MP3 for the desired take from the generating account. To produce its 48 kHz mono Vorbis runtime asset, substitute its input and output filenames:

```sh
ffmpeg -i input.mp3 -vn -map_metadata -1 -af volume=-4dB -ac 1 -ar 48000 -c:a libvorbis -q:a 4 output.ogg
```

The single bell combines eight damped oscillators with a seeded clapper transient. Rebuild its 16-bit mono PCM source from the repository root with `python3 audio/make_toll.py`. The packaged WAV has SHA-256 `82af4d0d4705664a7f06d23d489cfbe8ec3245b7af3d53cb60ce5e35e66fc233`. All three final files were decoded through FFmpeg and checked for duration, channel count and peak.
