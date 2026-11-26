# Widow’s Oculus source

The reference creature is the Wizard Eye from *Dungeon Master*. Its single eye and ranged threat become a stationary watcher built into the infirmary wall. The housing takes its shape from paired stone corbels, a mitred hood and a chapel oculus. All parts of the supplied image were generated for Vesper Ossuary. [Dungeon Master hint book](https://www.mocagh.org/ftl/dm-hintbook1-alt.pdf)

ImageGen produced concept.png as a front-facing, isolated study of an empty stone ring with bronze bands, heavy stepped haunches and a lower keystone. The image deliberately leaves the aperture clear for the separately authored lens and moving shutters. The Tripo CLI dry run in plan.json contains the exact image input and generation parameters. The P2 source mesh supplies the fixed masonry. Local geometry supplies the two emitters, the eye and its two independently hinged shutters.

The completed P2 image-to-model call cost 100 credits. The FBX contains 595 quads and 95 triangles. The finished enemy includes the housing, anchored hinge hardware, eye, shutters and emitters at 2,329 triangles. [Original input image](concept.png) · [P2 generation receipt](../tripo-out/widows-oculus-6e086ab2/task.json)

## Encounter handoff

Set the bottom of the housing 0.86 m above the floor, facing down a two-metre lane. The masonry root stays fixed for all three clips. During idle and advance, animate the gaze in place. During omen, the upper and lower shutters open toward the player and briefly hold. A proposed encounter beat sends crossing fans from the side emitters, leaving a central lane for a marked projectile that the player can catch and return to the exposed lens. Drive projectile and impact sounds from the same attachments.

| Exported joint | Native integration |
|---|---|
| Masonry | Wall mount |
| Emitter.L / Emitter.R | Positions for fan and marked projectile cues |
| UpperLid / LowerLid | Moving occluders and open-window indication |
| Lens | Central target for an aimed riposte |

The GLB contains the visible tell. Volley emission, player interception, hit resolution and headset timing belong to the native combat implementation.
