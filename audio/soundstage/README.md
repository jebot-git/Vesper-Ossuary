# Dungeon soundstages

The eight floor scores sit behind the existing room recordings and positional foley. Each takes a short section of CC0 music and shapes its frequency range and stereo width around the floor’s material. The music bus leaves the architectural responses, footsteps, enemy tells and impacts in the world mix. [Music source credits and licenses](sources/sources.json) · [Room-tone recording credits](../foley/sources/README.md)

| Floor | Exploration sound | Music source |
| --- | --- | --- |
| 1 · Quarantine Close | Sparse ward noises, a cooled flue and one glazed echo | Horror Atmosphere |
| 2 · Anatomical Theatre | Close-miked rustling that frays into two bowed scrapes | The Creep |
| 3 · Cinder Pumpworks | A low mechanical tone, contact-mic boiler vibration and reverse metal | Bleak Terminal |
| 4 · Winter Conservatory | Bright synth harmonics under the panes and a drift of leaves | When the Shadows Gather |
| 5 · Flooded Chancel | Muffled cavern voices, a hydrophone current and one low string | Dark Cavern Ambient |
| 6 · Astral Scriptorium | A suspended electronic cell and two string plucks at opposite sides | Fuhuiyolo |
| 7 · Mourning Viaduct | A hollow city tone with wind drifting across the parapet | Emptycity Background Music |
| 8 · Inverted Reliquary | A descending horror motif, reversed gate metal and bowed string | Ambient Horror Track 01 |

The floor score is the baseline. Refuge takes priority over combat, followed by gravity wells or gravity shifts, open sky and exploration. Outdoors opens the stereo field for weather. Safe rooms use softer upper harmonics and lower the floor score. Combat brings up a stronger pulse and holds for two seconds after engagement clears. Gravity uses a wide downward swell.

At 28% health or below, a heartbeat and breath texture plays over the current stage and lowers the other score loops by 25%. It clears above 38% health. The ambush accent marks a window breach, mimic reveal or double encounter. The trap accent marks a confirmed contact with the player. These accents share the score bus while the existing positional cues keep their emitters. During rhythm combat, the charted recording takes over the score bus.

| Context | Music source | Playback |
| --- | --- | --- |
| Outdoors | Night of the Streets (Horror/Suspense) | 22 s loop |
| Safe room | Safe Space | 21.6 s loop |
| Combat | Doom in the Morning | 18 s loop |
| Ambush | Horror Loop | 2.8 s accent |
| Heavily wounded | A Lurking Evil (Horror Ambience) | 13 s loop |
| Gravity | Menacing Otherworld | 17 s loop |
| Trap | Paranoid Truth | 1.8 s accent |

[Listen to the eight-floor review reel](../../review/dungeon-soundstages.opus). Every 12 seconds the reel enters the next floor. Start at 0:00 for the Quarantine refuge, 0:12 for the theatre trap and combat, 0:24 for the pumps, 0:36 for the conservatory exterior and ambush, 0:48 for injury and shelter in the chancel, 1:00 for the scriptorium’s gravity, 1:12 for the viaduct and 1:24 for the reliquary. These stereo edits use the dungeon’s production environment beds and architectural accents, with a 4 dB listening lift. In play, the native mixer positions foreground sounds from the tracked listener and attached emitters. Both reels use the same timeline for comparison. [First-pass reel](../../review/dungeon-soundstages-first-pass.opus)

## MOP1 file layout

Each file in `score/` holds one stereo cue. Integers are unsigned and little-endian. Frame counts use 48,000 stereo frames per second.

| Byte offset | Size | Contents |
| --- | --- | --- |
| 0 | 4 bytes | ASCII `MOP1` |
| 4 | 4 bytes | Number of playable frames |
| 8 | 4 bytes | Number of initial decoded frames to discard (pre-skip) |
| 12 onward | Repeated | A 2-byte packet length followed by that many bytes of raw Opus data |

Each packet decodes to 960 stereo frames (20 ms) and occupies 1–1,275 bytes before decoding. Skip the specified frames at the start, deliver exactly the playable frame count, and discard any padding in the final packet. To repeat a loop, reset the Opus decoder, seek to byte 12 and apply the pre-skip again. Each concurrently audible layer keeps its own decoder history. The `loop` field in [mixes.json](mixes.json) identifies the loops and one-shot accents.

## Rebuild

The cooker reads the archived music and room-tone recordings. It uses FFmpeg with libopus, NumPy and SciPy. The game files use Mecha Hack XR’s MOP1 container with stereo Opus at 48 kHz, 20 ms packets and a nominal 64 kb/s variable bitrate. Each header retains its exact playable sample count and decoder pre-skip. The two event accents taper to silence. The listening reel uses round-trip decoded score cues with the production ambience. The [mix ledger](mixes.json) records source positions, decoded levels, compression residuals and file hashes.

```sh
uv run --with numpy --with scipy tools/cook_soundstage.py
```
