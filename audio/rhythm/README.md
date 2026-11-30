# Vesper rhythm soundtrack

`playlist.json` preserves the ordered Vesper playlist and Suno's estimated beat times, bar positions, sections and tempo. All nine recordings are available in the runtime pack. [Play the ordered soundtrack](Vesper.m3u8). A chart alone is not a recording: `audio_present: false` means the corresponding song is not packaged and playback is silent. The native client falls back safely when a WAV is missing.

| Track | Estimated BPM | Length | Beat markers |
| --- | ---: | ---: | ---: |
| [Pro Se Salva (Remix)](0dd0740b-ba10-4643-ba2f-7690cb9d5c0d.wav) | 137.8 | 4:06 | 568 |
| [Ante Portas](a298d373-a591-4f03-8e2a-64d87d04da20.wav) | 129.6 | 3:00 | 390 |
| [Lower the Ladder](7ca2a76b-a79f-4f88-8ec3-9f193ee6541e.wav) | 135.1 | 4:07 | 558 |
| [Nocte Tacita Advancing](694b8e5c-3515-49f2-a540-ea9ee5344647.wav) | 137.7 | 3:09 | 436 |
| [Nocte Tacita Combat](a92ed4c9-2d86-4679-a5c9-7db4556a3a1e.wav) | 136.5 | 3:23 | 463 |
| [Nocte Tacita Intro](ee9c358d-c5e9-44ad-9661-6c518ee03b57.wav) | 136.0 | 1:09 | 158 |
| [Ash on My Sleeve](6320f3d2-33c4-4118-9b3f-df13612e0047.wav) | 138.4 | 5:01 | 695 |
| [Pro Se Salva](e75b11aa-3e15-43ee-b177-f2bd63745126.wav) | 138.9 | 4:03 | 564 |
| [Iron Liturgy](aced4b9d-9365-4bfd-b2cc-f6c4867ae94c.wav) | 141.6 | 3:03 | 434 |

[Downloadable combat charts](beatmaps) contain song-relative timestamps and the three loadout arrangements for dungeon seed 137. Each note specifies an action and, where applicable, a target region and direction. Regenerate them for a different seed with `build/dungeon_xr --root . --seed 137 --export-beatmaps audio/rhythm/beatmaps`. The in-game director adapts these requests to equipment, range and successful interceptions.

The recordings total 31 minutes 6.32 seconds; the runtime WAVs occupy approximately 239 MB before package compression. Beat counts exclude markers outside each recording.

These charts are provider estimates, not hand-verified transcriptions. A local three-band spectral-flux scan in consecutive 20-second windows found the strongest mid/high-frequency onset response within about 10 ms of the provider beats for both Nocte Tacita Intro and Iron Liturgy; low-frequency response varied. The scan's 64 ms analysis window limits timing precision, so no offset was applied. Both tracks still need listening or tap review, particularly their atmospheric openings.

After obtaining the authorized source WAVs at `source/<track-id>.wav`, regenerate the runtime WAVs and manifest with:

```sh
python3 tools/analyze_rhythm_playlist.py --order audio/rhythm/order.json --analysis-dir audio/rhythm/analysis
```

The order file is an array of objects with `id`, `title` and `duration`; the analysis directory contains the provider JSON for each id. Runtime WAVs are stereo 32 kHz PCM. The packager includes only audio named in the manifest and excludes source recordings. Playback loads one song on a background thread and follows the transport position and speed; changing speed also changes pitch. Provider beat locations are estimates and should be checked against the recordings.

For chart-only regeneration, add `--chart-only`. To analyze local audio without provider data, pass the ordered audio paths instead of `--order` and omit `--analysis-dir`; the local spectral-flux tracker produces estimated beats.

## Playing the prototype

The dungeon client starts with rhythm combat on. Use `build/dungeon_xr --dungeon --classic-combat` for the earlier combat mode. Approach a visible resident to enter combat. You can stand in place for the entire fight. The beat carries you through teleports, zooms, backflips and cartwheels around the group. Aim and strike during the landings. Finishing the group returns you to your exploration position. To retreat early, press Y on the left controller or pinch the left thumb and ring finger. The menu pauses the transport. Saving preserves the song and its position.

Two flankers attack alongside the lead resident. Count four beats. Both flankers strike on one, then one strikes on two and the other on four. Each warning traces the line from the attacker to where you were standing when it aimed. Move clear or meet the guard, then use the landing to line up a weapon or spell on any living opponent. Equipping a blade calls for guards, cuts, thrusts and counters. A firearm calls for aimed shots, interceptions and returns. Carrying both lets the score alternate between the two. A rifle uses the gun sequence and a polearm uses the blade sequence. A hollow diamond marks a catch; brackets on the enemy mark the requested body region. A cut arrow indicates the direction of travel. The track's beat timestamps place the attacks and its section boundaries vary the order of challenges.

A successful weapon action played on the beat earns extra practice. Meeting the requested action and anatomical target earns a larger bonus. Shots are timed at release and checked when they hit. Magic remains available with an empty hand throughout the song. The writing line pulses to the track. Finishing a recognized rune stroke on a beat adds practice in the completed spell’s discipline when the cast succeeds.

The [8-second native replay](../../review/rhythm-combat.mp4) shows the mixed loadout from the player’s view with Witchlight illuminating the group. The scripted player approaches, stands still through the maneuvers, retreats and walks back along the aisle. Its soundtrack follows the recorded playhead and gain. Regenerate it with `python3 tools/render_rhythm_preview.py` after building the Linux client.

The [Three.js animation study](../../tools/three_rhythm/README.md) compares two flanker wind-ups in the browser and in the native encounter replay.
