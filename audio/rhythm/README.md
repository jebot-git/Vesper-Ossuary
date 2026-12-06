# Vesper rhythm soundtrack

The dungeon and [Vesper soundtrack playlist](Vesper.m3u8) play four sets, each in Intro → Advancing → Combat order. The recordings keep their Suno clip IDs and current titles. [Source playlist on Suno](https://suno.com/playlist/912bca2d-86a3-41f9-abdf-042423700aad)

**Reserved for a future boss encounter.** [Ash on My Sleeve Boss](6320f3d2-33c4-4118-9b3f-df13612e0047.wav) stays in the archive with its timing analysis and chart. The dungeon rotation and runtime staging omit it.

| Track | Estimated BPM | Length | Beat markers |
| --- | ---: | ---: | ---: |
| [Nocte Tacita Intro](ee9c358d-c5e9-44ad-9661-6c518ee03b57.wav) | 136.0 | 1:10 | 158 |
| [Nocte Tacita Advancing](694b8e5c-3515-49f2-a540-ea9ee5344647.wav) | 137.7 | 3:10 | 436 |
| [Nocte Tacita Combat](a92ed4c9-2d86-4679-a5c9-7db4556a3a1e.wav) | 136.5 | 3:23 | 463 |
| [Ante Portas Intro](4b30c695-6faf-4d6b-873e-079635ddc78e.wav) | 133.8 | 2:37 | 351 |
| [Ante Portas Advancing](a298d373-a591-4f03-8e2a-64d87d04da20.wav) | 129.6 | 3:01 | 390 |
| [Ante Portas Combat](7ca2a76b-a79f-4f88-8ec3-9f193ee6541e.wav) | 135.1 | 4:08 | 558 |
| [Pro Se Salva Intro](aced4b9d-9365-4bfd-b2cc-f6c4867ae94c.wav) | 141.6 | 3:04 | 434 |
| [Pro Se Salva Advancing](0dd0740b-ba10-4643-ba2f-7690cb9d5c0d.wav) | 137.8 | 4:07 | 568 |
| [Pro Se Salva Combat](e75b11aa-3e15-43ee-b177-f2bd63745126.wav) | 138.9 | 4:04 | 564 |
| [Ritual of the Organ Intro](9ef573e2-5dcc-4a56-acb9-1e463446e9cd.wav) | 176.2 | 2:12 | 388 |
| [Ritual of the Organ Advancing](8d01b1fe-f73e-48d0-ae4d-a7f63272bc8d.wav) | 138.0 | 2:38 | 363 |
| [Ritual of the Organ Combat](487bd1b6-8519-4f18-8782-7a451d859739.wav) | 168.5 | 3:02 | 512 |

The [combat charts](beatmaps) give every beat a song-relative timestamp. Each row contains arrangements for blade, gun, mixed blade and gun, polearm, and rifle. An action of `rest` gives the player that beat to recover. During group fights a `flank` entry lets one visible side enemy take the lead action's place with a telegraphed strike. Seed 137 is checked in. Regenerate all charts deterministically from the WAV recordings with `python3 tools/generate_beatmaps.py` (or export raw native runtime charts with `build/dungeon_xr --root . --seed 137 --export-beatmaps audio/rhythm/beatmaps`).

## Audio-conditioned beatmap generation (`tools/generate_beatmaps.py`)

`tools/generate_beatmaps.py` implements a deterministic, pure Python + NumPy **Mapperatorinator-inspired** audio-conditioned sequence generator over the packaged 32 kHz WAV recordings:

1. **Multi-band STFT onset & energy extraction**: Computes beat-synchronized 2048-sample Hann STFT spectral flux (10 ms hop) across three bands — `sub_bass_flux` (30–140 Hz kick/impact), `mid_perc_flux` (140–2,000 Hz snare/melee pulse), and `high_lead_flux` (2,000–8,000 Hz hi-hat/melodic lead) — alongside normalized beat-window `rms_energy` and an 8-beat moving average `section_energy`.
2. **Musical structure & density conditioning**: Quiet intros and breakdowns (`section_energy < 0.28`) emit sparse, breathing cues with high rest ratios; mid-energy verses (`0.28–0.65`) run 2-beat/4-beat call-and-response phrases with phrase-boundary rests; high-energy kiai/choruses (`>= 0.65`) drive dense 4-beat and 8-beat combat phrases (`block -> slash`, `dodge -> shot -> shot`, `block -> slash -> dodge -> shot`).
3. **Autoregressive pattern grammar & invariants**: Generates each beat conditioned on `(sub_bass_flux, mid_perc_flux, high_lead_flux, section_energy, prev_action_1, prev_action_2, consecutive_defensive, phrase_pos)`. Enforces only the 4 basic actions (`block`, `dodge`, `slash`, `shot`) plus `rest`, strictly `<= 2` consecutive defensive cues across every kit and track, smooth alternating left/right/duck/jump directional flow, and kiai `flank` takeover cues on offensive beats only.

The 12 active recordings total 36 minutes 34.88 seconds and occupy 281 MB before package compression. Beat counts exclude markers outside each recording.

These charts are provider estimates, not hand-verified transcriptions. A local three-band spectral-flux scan in consecutive 20-second windows found the strongest mid/high-frequency onset response within about 10 ms of the provider beats for both Nocte Tacita Intro and Pro Se Salva Intro; low-frequency response varied. The scan's 64 ms analysis window limits timing precision, so no offset was applied. Both tracks still need listening or tap review, particularly their atmospheric openings.

Each track's `performance` array is aligned with its beat timestamps. `energy` measures relative beat-window RMS, `accent` measures relative three-band onset flux, `phrase` and `phrase_start` follow estimated provider sections subdivided into phrases of at most eight beats, and `rest` suggests a quiet release near a phrase boundary. The measurements are normalized within each track; they are guidance for the director, not manually authored directions or guaranteed safe action windows. Ingest generates the measurements when a recording is present. To recompute them from the packaged recordings, run `OPENBLAS_NUM_THREADS=1 python3 tools/annotate_rhythm.py`.

The [18-second scored excerpt](../../review/rhythm-choreography.mp4) compares the solo and group mixed-kit arrangements to *Pro Se Salva Advancing*. Watch the lead yield a beat to a side attacker while the solo version continues on the lead. Regenerate with `python3 tools/render_rhythm_choreography.py`.

## Choreography references

- *Metal: Hellsinger* gives the player a common pulse for different actions. The developer's music template places a separate beat track alongside the recording. We keep the original beat times, then measure accents to decide which attacks belong on them. [Developer walkthrough](https://news.xbox.com/en-us/2022/06/29/bow-down-before-the-beat-music-and-gameplay-become-one-in-metal-hellsinger/) · [Music template and example songs](https://cdn.metalhellsinger.com/modding/MetalHellsinger_Modding_Guide_v2.pdf) · [VR gameplay footage](https://store.steampowered.com/app/2878270/)
- *Pistol Whip* stages threats across a forward sightline and rewards timed shots. Vesper gives a flank one marked beat to take over, with a line showing where that enemy aimed. [Developer guide](https://www.cloudheadgames.com/post/how-to-play-pistol-whip-everything-you-ve-ever-wanted-to-know) · [Gameplay footage](https://store.steampowered.com/app/1079800/)
- *Synth Riders* links hand targets into visible paths. In Vesper a guarded diagonal sets up its reverse counter on the same side, giving the wrist a path through both beats. [Gameplay footage](https://store.steampowered.com/app/885000/) · [Official beatmap editor](https://store.steampowered.com/app/1121930/)
- *CYBRID* combines blade strikes, gunfire and evasion along a corridor. The mixed arrangement exchanges duties between hands and reserves the catch's next action for its return. [Developer demo description](https://www.altlabvr.com/cybrid-demo) · [Gameplay footage](https://store.steampowered.com/app/1636850/)
- *Hellsweeper VR* combines weapons, magic and aerial repositioning around enemies at different elevations. Vesper reserves a stable viewpoint through a defensive exchange when the lead is in reach. Magic remains available between and during scored gestures. [Publisher overview](https://www.vertigo-games.com/games/hellsweeper/) · [Movement and combat footage](https://store.steampowered.com/app/1341490/)

These adaptations use original Vesper charts. Sampled trailer frames informed target placement and sightlines. Timing comes from the Vesper recordings.

The four December 2 additions came from Suno as 48 kHz stereo WAVs with their provider timing analyses. The import used four WAV download credits. Runtime and source hashes are in `playlist.json`.

After obtaining the authorized source WAVs at `source/<track-id>.wav`, regenerate the runtime WAVs and manifest with:

```sh
python3 tools/analyze_rhythm_playlist.py --order audio/rhythm/order.json --analysis-dir audio/rhythm/analysis
```

The order file is an array of objects with `id`, `title` and `duration`; the analysis directory contains the provider JSON for each id. Runtime WAVs are stereo 32 kHz PCM. The packager includes only audio named in the manifest and excludes source recordings. The native mixer preloads the next song near the end of the current one and applies 40 ms edge fades. The transport follows the original recording and beat times. Changing playback speed also changes pitch. Provider beat locations are estimates and should be checked against the recordings.

For chart-only regeneration, add `--chart-only`. To analyze local audio without provider data, pass the ordered audio paths instead of `--order` and omit `--analysis-dir`; the local spectral-flux tracker produces estimated beats.

## Playing the prototype

The dungeon client starts with rhythm combat on. Use `build/dungeon_xr --dungeon --classic-combat` for the earlier combat mode. Approach a visible resident to enter combat. You can stand in place for the entire fight. The beat carries you through teleports, zooms, backflips and cartwheels around the group. Aim and strike during the landings. Finishing the group returns you to your exploration position. To retreat early, press Y on the left controller or pinch the left thumb and ring finger. The menu pauses the transport. Saving preserves the song and its position.

Watch the lead resident for the guard angle, cut arrow or anatomical target. A hollow diamond calls for catching a projectile. A successful guard gives you a counter, and a successful catch gives you an aimed return. Missing a defense turns its reply into an ordinary cut or shot unless the target is already open or the weapon holds a charge. Odd beats leave time to move or recover. Polearms and rifles have additional rests to finish a swing or cycle the lever.

During louder passages, a side resident can take a shot, cut or thrust off the lead's score and use that beat to strike. Its tell draws a line to where your chest was when it aimed. Lean clear or guard. Each beat has at most one scored demand. Quiet rests and paired defenses keep their space. The director can skip an attack when line of sight or time to telegraph is insufficient.

A successful weapon action played on the beat earns extra practice. Meeting the requested action and anatomical target earns a larger bonus. Shots are timed at release and checked when they hit. Magic remains available with an empty hand throughout the song. The writing line pulses to the track. Finishing a recognized rune stroke on a beat adds practice in the completed spell’s discipline when the cast succeeds.

The [8-second native replay](../../review/rhythm-combat.mp4) shows the mixed loadout from the player’s view with Witchlight illuminating the group. The scripted player approaches, stands still through the maneuvers, retreats and walks back along the aisle. Its soundtrack follows the recorded playhead and gain. Regenerate it with `python3 tools/render_rhythm_preview.py` after building the Linux client.

The [Three.js animation study](../../tools/three_rhythm/README.md) compares two flanker wind-ups in the browser and in the native encounter replay.
