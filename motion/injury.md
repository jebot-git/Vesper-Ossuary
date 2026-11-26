# Wounded enemy motion

[Compare intact and ruptured attack poses](../review/injury-motion.jpg). Each pair uses the same camera and the same tell and release frames, sampled from the published GLB.

Every enemy GLB includes four additional skeletal takes at 30 Hz. Blend its original idle, advance, attack or counter with the corresponding `rupture_idle`, `rupture_advance`, `rupture_attack` or `rupture_counter`. The four injury stages use weights of 0, 0.32, 0.68 and 1. The original geometry, bind pose and surface sockets are shared between takes.

The wounded gait has an asymmetric weight catch. The support limb stays folded as the torso passes it, then the attacking organ twitches on a shorter beat. During an attack the supporting side braces, the weapon joint draws inward, and the exposed part snaps outward on the impact or projectile frame. A smaller recoil continues into recovery. A tear in a moth's sail therefore changes the flight stroke, while a hound with an unhinged jaw turns the force of its lunge through its shoulders.

| Motion | Rigs and movement |
| --- | --- |
| Rib bellows | Upright heavy and ranged enemies bow the sternum and load one leg before releasing the weapon joint. |
| Thoracic hinge | Upright sweep and thrust fighters twist the chest sideways against a lagging support. |
| Split jaw | Short-backed quadrupeds drag one support while the muzzle snaps against the body pitch. |
| Inverted carapace | Multi-legged enemies lever the shell over a folding support and swing their weapon across that roll. |
| Torn sail | Fliers lose lift on one side, roll at the root and throw their shooting or striking limb against that rotation. |
| Visceral whip | Segmented, tailed and tentacled enemies wind across the body before a lateral lash. |
| Inverted mantle | Shells and optical housings tilt off centre; the valve, shutter or casting limb opens against the tilt. |
| Split casing | Fixed mechanisms and sparse rigs hold the housing at an angle while the jaw, quill or throat cycles independently. |

Attack tells hold through frame 24 and first contact or release occurs at frame 28. Counters tell through frame 15 and first release occurs at frame 20. Keep the original release events for every injury stage. For a directional guard use the per-stage axis baked from the transformed weapon socket. For a volley use the affected left, middle or right bank in the selected pose. The native `DungeonMotion::socket` and `draw` evaluate the same sampled matrices.

After regenerating the base GLBs, run `python3 tools/build_injury_motion.py`, then `python3 tools/build_attacks.py`, then `python3 tools/cook_dungeon_motion.py`. The authoring pass also accepts an existing enhanced GLB and replaces its previous injury takes. The native archive carries the eight residents' intact and wounded actions, joint memberships and surface markers. [Animation generator](../tools/build_injury_motion.py) · [Combat timing](../combat/attacks.json)
