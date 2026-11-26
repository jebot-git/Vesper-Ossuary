# Source recordings

These 18 mono FLAC excerpts come from CC0 field and foley recordings archived with Mecha Hack XR. They are cut from that project’s prepared masters. The `SOURCES` table gives the precise source filename and start and duration relative to that master. Vesper uses its own edits, balances, filter curves, pitch changes, resonators and loop boundaries. [Edit and extraction recipes](../../../tools/build_dungeon_foley.py)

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

Refresh these excerpts from the Mecha Hack XR checkout using the following command. Ordinary WAV builds use the FLACs directly. [CC0 dedication](https://creativecommons.org/publicdomain/zero/1.0/)

```sh
python3 tools/build_dungeon_foley.py --import-sources ../Mecha-Hack-XR
```
