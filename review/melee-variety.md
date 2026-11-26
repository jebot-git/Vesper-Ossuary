# First-person melee armory

Sexton’s Knocker ends 18 cm from the grip. Its stone knuckle sits just beyond the fingers, with daylight inside the bronze hoop. Last Processional reaches 1.35 m from the same grip origin. The player can see the second leather wrap below its three taper heads. These measurements use the most distant exported vertex, so they include offset, reversed and double-ended shapes.

| Grip and examples | Directional defense | Guard-break follow-up |
| --- | --- | --- |
| Across-palm grip · Sexton’s Knocker, Cistern Talon, Rose of Thorns | Present the knuckle bridge along the incoming line. The fingers sit below the bridge. | Move the stone crest, long central tooth or flower center through the revealed mark. |
| Rear grip · Iron Psalter, Empty Bier, Cloister Mill | Roll the cover band, coffin crosspiece or wheel spoke into the indicated orientation. The offset behind the face gives the tracked hand clearance. | Bring the gilded book spine, coffin corner or outer wheel tooth through the next mark. |
| Reverse or side grip · Archivist’s Feather, Auricle Hook, Oubliette Key | Use the quill’s ferrule bar, the hook’s upper bridge or the key’s bow as the visible line. | The quill and hook return below the hand. The key strikes to one side of its long exterior shaft. |
| One-handed blade · Vestry Shard, Sainted Sabre, Hourhand Rapier | Match the shard’s short quillon, the sabre’s bowed guard or the rapier’s blade line. | The glass point is held close. The curved sabre and long clock hand reward distinct travel arcs. |
| Suspended or offset head · Hearse Lantern, Matins Clapper, Merchant Scales | Present the lantern brace, bell band or broad balance beam. | The painted mark follows the hanging head or pan. Their silhouette and contact stay rigid throughout the exchange. |
| Spaced grip · Requiem Crook, Pallid Moon, Tithe Chisel, Bone Ladder, Last Processional, Mourning Oar, Sunken Abbot | The second tracked hand meets the separate hide wrap. The crook and glaive guard on the shaft. The other five define guards on their crosspiece, rung or paddle rib. | Follow the exposed mark with the individual crescent, tooth, wedge, fork, taper or paddle tip. Sunken Abbot carries a second counterweight below the primary hand. |

## Reference language

*Bloodborne* supplies specific silhouette cues. Logarius’ Wheel informs the radial blocking surface of Cloister Mill, Beast Claw the unequal teeth of Cistern Talon, and Burial Blade the off-axis sweep of Pallid Moon. The chapel’s bronze tracery, taper heads, bindings and liturgical shapes distinguish the finished meshes. [Bloodborne weapon gallery](https://www.bloodborne-wiki.com/p/in-game-galleries.html)

The *Dungeon Master* and *Chaos Strikes Back* weapon families informed the compact mass of Choir Rattle, the reverse quill of Archivist’s Feather and the long head of Mourning Oar. *Legend of Grimrock* supplied the Fist Dagger, Cutlass, Ogre Hammer, Flail and Legionary Spear as references for distinct grip and reach classes. Each weapon names its reference in its combat metadata. [Dungeon Master and Chaos Strikes Back object tables](https://www.dianneandpaul.net/CSBwin/DSA.pdf) · [Grimrock weapon object names](https://mail.grimrock.net/forum/viewtopic.php?t=3099&start=50)

## Runtime handoff

Read the individual profile in the GLB mesh’s `extras.vesperCombat`. Positions are GLB-local metres after the modeled wrist pitch. The primary grip is the origin. A non-null `supportGrip` sits inside the second wrap, 24–36 cm from the primary hand. Use both endpoints of `guardSegment` to compare tracked weapon orientation with the encounter cue. During the opening, sweep the `strikeFace` disk between consecutive tracked samples. Its center identifies the intended striking detail, and its unit normal points out of that contact. The authored disk radius provides gameplay tolerance around narrow tips and teeth. [Melee profile source](../library/melee_profiles.json)

Twenty-five recipes changed shape. The seven retained silhouettes are Hearse Lantern, Court Seal, Sainted Sabre, Hourhand Rapier, Choir Rattle, Widow Braid and Matins Clapper. All 32 have individual profiles. Private Blender exports measured 180–552 indexed triangles each, one material surface, working atlas bindings and valid UV areas. Eleven evenly spaced samples per guard lay within 16 mm of the rendered triangles. Every strike center lay within 2 mm. The individual pole grips put their support sockets 20–21 mm inside the visible shafts. Wrist comfort, hand clearance in motion and encounter timing still need a headset playtest.
