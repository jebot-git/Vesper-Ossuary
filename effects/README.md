# Combat markers

The native client draws the faceted meshes from the retro VFX study. The Warden's guard rail occupies the plane where the player presents the blade. A ranged warning marks the emitter and points into the open lane. A hit, catch or parry leaves a brief mark at its actual world contact. Both eyes see the same geometry. Incoming marks turn towards the head and shrink near the visor so crossing shots leave the adjacent lane visible. [Tracked guides](../native/melee_cue.hpp) · [Source models and effect guide](../prototypes/retro_vfx/README.md)

| Read | Player response |
|---|---|
| Closing marks on a rail | Present the blade along its axis before the commitment. |
| Arrows on opposite sides | Lean either way and clear the incoming sweep. |
| A signed cut or three arches in depth | Cut along the arrow or thrust through the opening. |
| A hollow diamond approaching head-on | Intercept at the pistol aperture, or return the bolt with a committed blade stroke. |
| Crossed strokes approaching head-on | Step through the indicated lane or meet the projectile with the blade. |

## Timing

The cadence encounters run at 100 beats per minute. Rhythm encounters follow the current track's beatmap. The attack pose, tell and impact use the encounter clock. The motion paths of a volley retain their authored lanes. Successive waves occupy separate subdivisions so a player can dodge one group and intercept the next. Guards, catches, cuts and thrusts are evaluated against tracked movement throughout their action windows.

The side-by-side capture follows a tracked sabre guard through PARRY and the counter opening, alongside a Lamp Medusa volley. Reproduce it with `python3 tools/render_combat_phrase.py` after building `dungeon_xr`. [Native combat replay](../review/combat-phrase.webp) · [Selected frames](../review/combat-phrase.jpg)

## Native art

Run `python3 tools/cook_retro_vfx.py` from the repository root after changing the study art. The cook packs all 34 GLBs into `effects/retro-vfx.bin`. It bakes the source material and texture samples into the mesh vertex colours. Four six-frame RGBA strips supply sparks, smoke, ichor and rune details at their original pixel resolution. The client positions and animates the effects from tracked actions, projectile trajectories and encounter events. A guard break or chest opening also emits the study effect assigned to that district's signature denizen. [Cooker](../tools/cook_retro_vfx.py) · [Native mesh reader](../native/retro_vfx.hpp) · [Flipbook renderer](../native/retro_flipbook.hpp)
