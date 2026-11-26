# Two beasts at encounter distance

Both designs face the player from the next two-metre square. The baked poses provide animation and attachment points for the native combat implementation. Percentages below are fractions of the exported `omen` clip.

## Pallbearer Sow

The **Maneater Boar in Bloodborne** supplies the low, charging body and forward tusks. This infirmary beast carries a brass-strapped coffin. One tusk broke off, and its handlers riveted a coffin corner over the damaged cheek. The surviving ivory tusk curves out on the player's right, giving the animal an identifiable attack side. The roots of the tusk and cheek plate each have their own joint. [Reference creature](https://www.bloodborne-wiki.com/2015/03/maneater-boar.html)

In the 1.83-second tell, `head` turns and `sweep_tusk` rises from 0.90 m to 1.27 m at the 62.5% sample. The hooves stay planted. The proposed melee exchange is a descending diagonal sweep from the raised side. The player angles the weapon across that path. A guard impact should sound at the ivory contact point. On guard break, recoil `cheek_guard` to reveal the oxblood brow marker for the counterstroke. Bind the guard and sweep contacts to their respective moving joints.

## Lamp Medusa

The **Wizard Eye in Dungeon Master** supplies the hovering, central-eyed spellcaster. This version resembles a shuttered apothecary lamp. Eight trailing extremities carrying votive bulbs help the glass body read against the ceiling. Its forward-facing brass-rimmed sconces stand apart from the central oxblood pupil. [Dungeon Master hint book, monster descriptions](https://www.mocagh.org/ftl/dm-hintbook1-alt.pdf)

During the 1.73-second tell, `emitter.L` and `emitter.R` lift and the paired `shutter` joints swing open. A prototype volley can cast shallow fans outward from the two sconces, leaving a central return lane. Send one marked bead down that lane as the doors open. The player intercepts it and aims the riposte at `lens`. Place the winding sound at the sconces and the successful return sound at the pupil.

The exported mesh was reimported and sampled from an eye height of 1.55 m, two metres ahead of the lens. Rays aimed 4 cm either side of its center met the two closed shutters at rest, reached the moving lens at 35%, 50%, 62.5% and 75%, and met the shutters again at 87.5% and 100%. These are sampled visibility points for tuning a playable return window.

## Geometry checks

| Export | Triangles | Materials | Sampled ground clearance in the tell |
| --- | ---: | ---: | --- |
| Pallbearer Sow | 1,108 | 1 | Hooves grounded within 1 mm at all seven samples |
| Lamp Medusa | 2,004 | 1 | Lowest pendulum at least 0.18 m above the floor |

Both exports pass the pack's triangle, UV and atlas-binding checks and retain the `idle`, `advance` and `omen` clips. Cloth, scales, iron wear and bone detail come from the shared ward atlas.
