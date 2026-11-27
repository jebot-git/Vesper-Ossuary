# The bailiff and the mirror choir

These two existing enemies have new geometry and joint-weighted tells for inspection from one two-metre square away. Coordinates below are glTF model-space metres in the rest pose, Y up and +Z toward the player. At runtime, sample the named node on the current pose and apply the actor transform to place the contact or emitter.

## Latch Bailiff · melee

The reference is the **animated knight on level twelve of Dungeon Master**. Its enclosing armour and weapon-bearing arms become a gaoler with a padlock helmet, an oversized ward key, and a shield shaped like the gate it guards. The prongs and open sights let the player see its facing against a dark doorway. Brass identifies its guard hardware and red sealing wax identifies the vulnerable sternum. [Dungeon Master clue book, “The Knights Level”](https://www.mocagh.org/ftl/dm-anaias.pdf)

In the guard pose the iron shield boss covers the seal. During **omen**, the shield turns edge-on and the square key bit rises outward on the opposite side. The intended exchange is a directional guard against the returning diagonal stroke. A guard break holds the open posture long enough for a tracked counterstroke across the seal. The encounter controller owns damage and break timing.

| Joint | Rest position (X, Y, Z) | Use |
|---|---|---|
| GateGuard | (−0.199, 1.321, 0.266) | Shield hinge at wrist. The shield mesh supplies the contact surface. |
| KeyBit | (0.616, 2.059, 0.190) | Track the raised brass key head and its arc. |
| WardSeal | (0, 1.320, 0.241) | Centre of the wax follow-up target. |

## Mirrorgraft · ranged

The reference is **Bloodborne’s Winter Lantern**. Its threatening cluster of eyes becomes a crown of three stalk-mounted mirrors surrounding a split faceplate. Each mirror has a visible dark pupil. Two silver-edged teal leaves shut over a contrasting red-and-wax iris. The three eyes orient separately as the leaves rotate outward. [Winter Lantern reference](https://www.bloodborne-wiki.com/2015/06/winter-lantern.html)

The intended volley sends shallow fans from the outer two eyes and a marked returnable note from the high central eye. At the crest of **omen**, the leaves open an unobstructed shot at the iris. Intercept the marked note with a tracked weapon and aim the riposte into that aperture before the leaves recover. Pattern emission, interception and hit resolution belong to the native combat controller.

| Joint | Rest position (X, Y, Z) | Use |
|---|---|---|
| ChoirEye1 | (−0.240, 1.855, 0.100) | Left fan source |
| ChoirEye2 | (0.010, 2.025, 0.040) | Central returnable note |
| ChoirEye3 | (0.225, 1.900, 0.089) | Right fan source |
| ReturnIris | (0, 1.701, 0.227) | Riposte target |
| MirrorLid.L / MirrorLid.R | On either side of the iris | Visible gates driven through opposing 79° turns |

## Export verification

Both meshes use the shared color and roughness/metalness atlases on a single indexed surface. The Bailiff has 1,736 triangles and 15 joints. Mirrorgraft has 1,670 triangles and 18 joints. Their idle, advance and omen clips are baked into the GLBs.

The exported meshes were reimported into Blender and viewed from 2.12 m down the lane at 1.52 m eye height. A ray from that eye to the animated centre of each target first hit **GateGuard** or **MirrorLid.L** in the closed pose. At approximately 62% of omen the same test first hit **WardSeal** or **ReturnIris**, respectively. Those measurements establish visible openings on the posed meshes. A headset encounter remains necessary to tune the playable windows.

## The bell, reliquary and wall eye

The Infirmary Warden’s two vocal folds hang at different lengths below its brass mask and in front of the mantle. The gap between them stays dark at one square. Three strips of muscle leave the collar and cross in front of the right shoulder. They stay with the chest as the bell turns. The floor pivot and the bell’s crown height are preserved.

The Last Visitor’s six arms now lift perforated webs with their elbows. Each web has a tapered opening between the brass arm and the reliquary. The returning shot can still reach the glass pendulum between two uneven lobes of tissue. The webs and lobes use the existing arm and pendulum joints.

The Widow’s Oculus closes two fleshy lid margins over its lens. Six exposed muscle insertions terminate outside the glass iris. The lids descend with the shutters, and the masonry stays anchored throughout the wounded poses. Both apparitions reuse their archived Tripo shells. The new tissue, colour placement and UVs were authored locally.
