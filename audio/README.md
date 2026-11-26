# Last Round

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
