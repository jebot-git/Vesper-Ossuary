# Source recordings

The archived mono FLACs contain edits of identifiable recordings. The three impulse responses carry Conner’s MIT license. All remaining source recordings below are CC0. The generator stores the names of the actual inputs used for each cue. [Cue ledger](../cue-sources.json) · [Edit and extraction recipes](../../../tools/build_dungeon_foley.py)

| Excerpt | Recordist and original |
| --- | --- |
| `hide`, `boot`, `brush` | Jan Schupke (Vehicle), quiver squeeze, leather boot jump and arrow feathers in the CC0 section of [Tinysized SFX](https://opengameart.org/content/fantasy-sound-effects-tinysized-sfx) |
| `grit1`, `grit2`, `grit3` | Joseph Sardin, three footfalls from [Steps on Gravels](https://bigsoundbank.com/steps-on-gravels-s0510.html) |
| `catch` | Joseph Sardin, [Ratchet tensioner](https://bigsoundbank.com/ratchet-tensioner-s1824.html) |
| `clank`, `thud` | Brian MacIntosh, [Mechanical Sounds](https://opengameart.org/content/mechanical-sounds) and [Metal Impact Sounds](https://opengameart.org/content/metal-impact-sounds) |
| `wind`, `flue`, `boiler`, `fire` | Joseph Sardin, [Whistling of the Wind #2](https://bigsoundbank.com/whistling-of-the-wind-2-s0155.html), [Chimney of smoke that cools](https://bigsoundbank.com/chimney-of-smoke-that-cools-s1161.html), [Boiler at the geofon](https://bigsoundbank.com/boiler-at-the-geofon-s2751.html), [Fireplace #3](https://bigsoundbank.com/fireplace-3-s2855.html) |
| `leaves` | Anya_Media, [trees rustling in the wind](https://freesound.org/people/Anya_Media/sounds/523389/) |
| `rain` | SignatureSoundsOrg, [Rain_Hitting_Window_9](https://freesound.org/people/SignatureSoundsOrg/sounds/869851/) |
| `water` | Salomé Lubczanski, [Hydrophone underwater flow](https://freesound.org/people/Salom%C3%A9_Lubczanski/sounds/733812/) |
| `drips` | hoshisato, [rain and drips](https://freesound.org/people/hoshisato/sounds/853565/) |
| `thunder` | Joseph Sardin and Axeline T., [Thunder #2](https://bigsoundbank.com/thunder-2-s3113.html) |
| `gate_metal` | Joseph Sardin’s barn barrier closure, Mecha acoustic master from the published preview, interval 1.078–1.778 s. [Metal barrier](https://bigsoundbank.com/grinding-metal-barrier-closure-2-s2359.html) |
| `hammer` | Jan Schupke’s second metal hammer strike from Tinysized, cut from 0.016 s for 0.280 s by Mecha. [Tinysized SFX](https://opengameart.org/content/fantasy-sound-effects-tinysized-sfx) |
| `pane` | Joseph Sardin’s car-window knock, Mecha stalker master. [Car window](https://bigsoundbank.com/toc-toc-on-car-window-s0618.html) |
| `effort`, `breath` | *Breathless man*, BigSoundBank 1103. Two separate edits begin at 5.57 s and 4.16 s in the original BWF and last 0.62 s and 0.67 s respectively. [Field recording](https://bigsoundbank.com/breathless-man-s1103.html) |
| `bowed_string` | Joseph Sardin, *Violin, 4 strings, beginner 1*, BigSoundBank 1559. Edited from 0.10 s for 1.34 s. [Violin](https://bigsoundbank.com/violin-4-string-beginner-1-s1559.html) |
| `plucked_string` | faeli83, *Instrument string*, BigSoundBank 0725. First 2.58 s of the original BWF. [Plucked string](https://bigsoundbank.com/instrument-string-s0725.html) |
| `chapel` | kgeshev, *BELL.wav*. The bank reads the shared archived publisher MP3 and trims the 89 ms pre-roll. [Bell credit and source archive](../../README.md#last-round) |
| `yard_ir`, `vault_ir`, `cage_ir` | Conner, copyright 2022. Measured responses from the Angled Loading Dock, Firenze Parking Garage and OCCC Freight Elevator. Vesper uses the first 1.10 s, 1.90 s and 0.45 s respectively of Mecha’s local masters, downmixed to mono. [Pinned IR Library](https://github.com/johnmatter/ir-library/tree/07cbb6f8779a4a448d02355c355f0cef8916b78d) · [MIT license](LICENSE-Conner.txt) |

The independent BigSoundBank master SHA-256 values are `ad2080e418bb13ebe79ddcde296cf122bf7f09cc30778cedca7c878545a82bf8` (1103), `00530fc2dc9bff01554a550629e9a5b0ed569f62185ebe66264431c7255b7bd5` (1559), and `c935dc439d5e19a1a826acca4e04724e19a9b33531b42a25989a2b4913558e55` (0725). To refresh their FLAC excerpts, place the original numbered BWF files in a directory and pass it to `tools/build_dungeon_foley.py --import-field DIR`. Ordinary builds read the checked-in excerpts.

Refresh these excerpts from the Mecha Hack XR checkout using the following command. Ordinary WAV builds use the FLACs directly. [CC0 dedication](https://creativecommons.org/publicdomain/zero/1.0/)

```sh
python3 tools/build_dungeon_foley.py --import-sources ../Mecha-Hack-XR
```
