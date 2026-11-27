# Wounded enemy motion

[Compare intact and ruptured attack poses](../review/injury-motion.jpg). Each pair uses the same camera and the same tell and release frames, sampled from the published GLB.

Every enemy GLB includes four additional skeletal takes at 30 Hz. Blend its original idle, advance, attack or counter with the corresponding `rupture_idle`, `rupture_advance`, `rupture_attack` or `rupture_counter`. The four injury stages use weights of 0, 0.32, 0.68 and 1. The original geometry, bind pose and surface sockets are shared between takes.

The wounded gait has an asymmetric weight catch. The support limb stays folded as the torso passes it, then the attacking organ twitches on a shorter beat. During an attack the supporting side braces, the weapon joint draws inward, and the exposed part snaps outward on the impact or projectile frame. A smaller recoil continues into recovery. A tear in a moth's sail therefore changes the flight stroke, while a hound with an unhinged jaw turns the force of its lunge through its shoulders.

The Bridle Hound trots on diagonal leg pairs. The archived Kimodo sway shifts weight between them while the head steadies the muzzle. During the warning, the archived MotionBricks brace curve loads the haunches and opens the hinged jaw. The right foreleg carries the wound, and the lower jaw opens farther when the injured hound releases its tackle. The Choir Clam rests on its siphon as its front and rear valves lift by different amounts. During advance the rear valve trails the front. At volley release the valves open and the throat cluster rises on its own joint, carrying the weak point with it. The injured rear valve folds away from the choir. Both creatures use the original 30 Hz event schedule. Their wounded roots follow the lowest posed vertex at each sample to preserve the intact clip’s ground contact and any airborne interval. [Archived motion curves](README.md)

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

The procession follows each rig’s supports. Biped knees flex during swing, quadrupeds exchange diagonal pairs, and adjacent arthropod legs alternate. Wing roots beat together with a delay in the trailing membranes. The Visitor’s arms move in sequence around its suspended pendulum. Segmented bodies pass a lateral bend down the chain. The Last Archivist’s press platen rises 65 mm and strikes 83 mm below rest. The Organ Votary’s pipe rank rises 48 mm and recoils 52 mm below rest. The wounded slides travel 68% of these distances on the same vertical guides, giving the platen 44.2 mm of rise and 56.4 mm of strike, and the pipes 32.6 mm of rise and 35.4 mm of recoil. The Oculus maintains a fixed masonry mount during its injured motions.

The anatomy recipe identifies the removable joint used in each wounded take. The offline baker samples the full posed surface to match the intact clip’s clearance at each frame, including a flier’s lift or a runner’s hop. Run `python3 tools/check_enemy_motion.py` to exercise every exported enemy, or append enemy IDs to check selected rigs.

At full separation, the native player evaluates the retained and detached support surfaces after blending the wounded poses. If the detached limb held the body above the floor, the body and its surface sockets lower together by that gap. This preserves the original clearance of a floating or hopping character. The Salter of Names settles 100.5 mm at attack frame 24. The seven other native residents can use their original offsets throughout the wounded clips. The anatomy manifest lists the potentially lowest corners for each exported rig in `separationSupportCorners`. An empty list means that a retained surface already supplies support throughout playback.

After regenerating the base GLBs, run `python3 tools/build_injury_motion.py`, then `python3 tools/build_attacks.py`, then run both `python3 tools/cook_injury_anatomy.py` and `python3 tools/cook_dungeon_motion.py`. The authoring pass also accepts an existing enhanced GLB and replaces its previous injury takes. The native archive carries the eight residents' intact and wounded actions, joint memberships and surface markers. [Animation generator](../tools/build_injury_motion.py) · [Combat timing](../combat/attacks.json)
