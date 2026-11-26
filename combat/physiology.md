# Injury and transformation

A Bridle Hound loses a foreleg; its damaged gait and unfolding mandible can still announce a tackle. A Catafalque Kite sheds a wing and attacks with a tissue sail. A Choir Clam opens a valve around a fleshy bloom. The production bank binds the wound opening, organic weapon and detachable part to the actual posed surfaces of each enemy. Its eight weapon shapes include a siphon, lancet, mandible and bellows. [Anatomy bindings](anatomy.json)

## Reading an encounter

| Enemy health remaining | Visible change | Combat consequence |
| --- | --- | --- |
| Above 75% | A closed seam pulses and the organic weapon moves with its host. | Baseline gait and attack. |
| 75% or less | The seam opens. A wet wound and floor traces appear. | The first injury pose changes the gait and swing. |
| 50% or less | The cavity opens farther and the internal weapon extends. | Injured residents can alternate an attack with a faster counter. |
| 25% or less | A part separates from the original mesh. Bone and tendon protrude from the stump. | The last living pose has the strongest asymmetry. Read the new guard line. |
| Zero | The host collapses beside its detached part. | The resident ceases attacking. Its remains persist on return. |

Health damage drives the transformation. Guard pressure alone can open a counter window. The enemy commits to its aim during the tell. Move off the committed line to evade, meet the indicated axis with a melee guard, or intercept a marked projectile with a ranged weapon’s interception disk and fire back at the open weak point. The attack animation, weapon and projectile sockets use the same 30 Hz clock. Up to 96 short-lived fluid drops share one room budget, and grounded pools flatten against the floor.

All 67 enemies ship their damaged motions in portable GLBs. Eight residents currently appear in the first dungeon. The stage-specific guard directions, clip names, weapon sockets and volley events live in the combat manifest. [Attack data](attacks.json)

## First-person death

Health and recorded wounds affect bare skin and the worn arm layer. The avatar progresses from bruising through a split and exposed anatomy to avulsion. At death the right hand separates in world space. Tracking continues so the player can look down at the injury. Held items fall to the floor, attacks stop, and the checkpoint retains death. A fresh dungeon run or a living checkpoint starts play again. [Player injury rules and gallery](../player/injuries.md) · [Enemy progression gallery](../review/enemy-injuries.jpg) · [Motion design](../motion/injury.md)

The fitting room can render the sequence with `./build/fitting_room --review-injuries /tmp/vesper-injuries`.

## Reference direction

- *The Thing* informed the independently moving tissue inside a familiar silhouette. [Universal’s blood-test scene](https://www.youtube.com/watch?v=M2o2FRwn_hg)
- *Dead Space* informed visible damage depth and a severance that changes the outline at room distance. [Motive on the Necromorph damage system](https://www.ea.com/games/dead-space/dead-space/news/inside-dead-space-2-new-necromorph-nightmare)
- *Silent Hill* informed the pause between an apparently inert posture and an abrupt, committed movement. [PlayStation’s Silent Hill 2 hands-on](https://blog.playstation.com/2024/08/19/silent-hill-2-hands-on-report/)
- *Biohazard 4* informed a second attack silhouette emerging from the host. The ossuary uses its own organs, skeletons and fittings for this transformation. [Capcom’s Ganado creature entry](https://game.capcom.com/residentevil/en/exfile-1-4.html)
