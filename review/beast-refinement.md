# Beasts at encounter distance

These designs face the player from the next two-metre square. The baked poses provide animation and attachment points for the native combat implementation. Percentages below are fractions of the exported `omen` clip.

## Pallbearer Sow

The **Maneater Boar in Bloodborne** supplies the low, charging body and forward tusks. This infirmary beast carries a brass-strapped coffin. One tusk broke off, and its handlers riveted a coffin corner over the damaged cheek. The surviving ivory tusk curves out on the player's right, giving the animal an identifiable attack side. The roots of the tusk and cheek plate each have their own joint. [Reference creature](https://www.bloodborne-wiki.com/2015/03/maneater-boar.html)

In the 1.83-second tell, `head` turns and `sweep_tusk` rises from 0.90 m to 1.27 m at the 62.5% sample. The hooves stay planted. The proposed melee exchange is a descending diagonal sweep from the raised side. The player angles the weapon across that path. A guard impact should sound at the ivory contact point. On guard break, recoil `cheek_guard` to reveal the oxblood brow marker for the counterstroke. Bind the guard and sweep contacts to their respective moving joints.

## Lamp Medusa

The **Wizard Eye in Dungeon Master** supplies the hovering, central-eyed spellcaster. This version resembles a shuttered apothecary lamp. Eight trailing extremities carrying votive bulbs help the glass body read against the ceiling. Its forward-facing brass-rimmed sconces stand apart from the central oxblood pupil. [Dungeon Master hint book, monster descriptions](https://www.mocagh.org/ftl/dm-hintbook1-alt.pdf)

During the 1.73-second tell, `emitter.L` and `emitter.R` lift and the paired `shutter` joints swing open. A prototype volley can cast shallow fans outward from the two sconces, leaving a central return lane. Send one marked bead down that lane as the doors open. The player intercepts it and aims the riposte at `lens`. Place the winding sound at the sconces and the successful return sound at the pupil.

The exported mesh was reimported and sampled from an eye height of 1.55 m, two metres ahead of the lens. Rays aimed 4 cm either side of its center met the two closed shutters at rest, reached the moving lens at 35%, 50%, 62.5% and 75%, and met the shutters again at 87.5% and 100%. These are sampled visibility points for tuning a playable return window.

## Geometry checks from the first Sow and Medusa pass

| Export | Triangles | Materials | Sampled ground clearance in the tell |
| --- | ---: | ---: | --- |
| Pallbearer Sow | 1,108 | 1 | Hooves grounded within 1 mm at all seven samples |
| Lamp Medusa | 2,004 | 1 | Lowest pendulum at least 0.18 m above the floor |

Both exports pass the pack's triangle, UV and atlas-binding checks and retain the `idle`, `advance` and `omen` clips. Cloth, scales, iron wear and bone detail come from the shared ward atlas.

## Bridle Hound and Choir Clam

The Hound takes its low pursuit posture from *Bloodborne*’s hunting dogs. On the next two-metre square the high shoulder blades and pinched waist lead the eye to a brass bridle holding an ivory lower jaw apart. The hound shifts weight across diagonal leg pairs, braces through its haunches and opens its jaw before the tackle. During injury the right foreleg can separate while the jaw continues moving on its own hinge. The Quarantine Close patrol uses this rig.

The Clam compares the spell warning of *Dungeon Master*’s Materializer, whose globe turns solid before it casts, with an opening cluster of three pleated throats. The front shell has a low notch, and the rear valve carries branching mineral seams. The valves open to cast, exposing the central throat for an aimed return. It follows the moving `choir` joint. The rear valve can separate independently. The Clam ships in the portable bestiary.

| Export | Previous triangles | Revised triangles | Rest height | Moving anatomy |
|---|---:|---:|---:|---|
| Bridle Hound | 1,200 | 2,084 | 1.257 m | Lower jaw hinged below the existing head socket |
| Choir Clam | 688 | 1,252 | 0.955 m | Independent valves and a rising throat cluster |

Both have a floor pivot, face glTF +Z and use one indexed surface under their 5,000-triangle caps. The hound uses a swept brindle and a paler muzzle. Growth lines follow the shell fans, while the throats use directional wet folds. The shared base-colour and ORM maps retain their 512 × 512 dimensions. The recipes and poses were authored locally using the archived Kimodo and MotionBricks curves.

The comparison pairs archived roster portraits with new renders from the published GLBs. The held tell is frame 24 and the injured release is frame 28 at 30 Hz. Regenerate it with `blender -b --factory-startup --python-exit-code 1 -P tools/render_injury_motion.py -- --beasts`. [Portraits and poses](beast-refinement.jpg) · [Wounded motion](../motion/injury.md)

## Design comparisons for the rest of the bestiary

Each row pairs one feature of a reference creature with the feature a player can read from the next square. The *Dungeon Master* comparisons draw on the monster guide's descriptions of bites, spellcasting and armour. The *Bloodborne* comparisons use the creatures' silhouettes, including the antlered Cleric Beast and the low Blood-starved Beast. [Dungeon Master monster guide, pp. 7–11](https://mocagh.org/ftl/dm-hintbook1.pdf) · [Bloodborne creature miniatures, p. 4](https://resources.cmon.com/Bloodborne-Rulebook-Final.pdf)

### Hooves, paws and shells

| Beast | Reference creature | Feature in the reference | What the player sees in the ward |
|---|---|---|---|
| Processional Hart | *Bloodborne* · Cleric Beast | Branching antlers enlarge the head silhouette. | Lamps hang between the tines. A forked throat ruff drops clear of the forelegs as the rack dips for a tackle. |
| Pallbearer Sow | *Bloodborne* · Maneater Boar | A forward tusk makes the charge readable head-on. | One sweeping tusk opposes a broken, iron-plated cheek. Two leather girths carry the coffin over its shoulders. |
| Siphon Courser | *Dungeon Master* · Magenta Worm | A bite delivered from the leading end of a long body. | Six legs drive a hollow, bone-toothed sucker straight at the player. Red flaps mark the narrow flanks. |
| Sacristy Terrapin | *Dungeon Master* · Rockpile | A low mass of stone doubles as armour. | A chapel spire rides on four splayed legs. Overlapping scutes flare below the windows around the shell. |
| Grave Shingle | *Dungeon Master* · Rockpile | Individual stones break up a solid defensive surface. | Funeral plaques overlap from the hump to the tail. Three curved digging claws brace each forefoot behind the probing tongue. |
| Triptych Lynx | *Bloodborne* · Blood-starved Beast | A lean quadruped carries its head out in front of the shoulders. | Layered cheek tufts frame a pale death mask. The three high tails remain visible above the head when it crouches. |
| Candle Ewe | *Dungeon Master* · Materializer | A bright central mass announces a spell. | The middle of three candle heads casts between wax-fleeced shoulders. Flared ears and thick drips distinguish the side heads from the candles. |

### Armoured crawlers

| Beast | Reference creature | Feature in the reference | What the player sees in the ward |
|---|---|---|---|
| Hearse Crab | *Dungeon Master* · Giant Scorpion | Raised pincers put the attack ahead of the body. | The shield claw contrasts with the narrow picking claw. Pleated gill covers fringe a wide, low carapace. |
| Clockglass Widow | *Dungeon Master* · Oitu | Long, jointed legs surround a compact body. | Eight legs carry two hourglass reservoirs. Toothed feeding combs sit directly below the row of red eyes. |
| Sexton Scorpion | *Dungeon Master* · Giant Scorpion | The arched tail can strike over its own pincers. | A venom duct curls through the sexton's bell, ending in a point below its brass lip. |
| Incense Train | *Dungeon Master* · Magenta Worm | A long, low body advances along the passage. | Seven legged segments follow the head. Paired red flaps vent the three censer-bearing segments. |
| Margin Mantis | *Dungeon Master* · Giant Scorpion | A pair of conspicuous forelimbs telegraphs the strike. | Each hooked blade folds onto a pleated muscle. Leaf-shaped wing covers taper behind the narrow waist. |
| Sluice Beetle | *Dungeon Master* · Animated Armour | Hard outer plates give a moving enemy the outline of equipment. | A shovel horn leads the head. Thin parchment flight wings project beneath the iron valve-wheel covers. |
| Votive Flea | *Dungeon Master* · Giant Wasp | A small insect can close a gap rapidly. | Long heel tendons and a broad spring pad turn the attack into a bound from the floor, with the tiny lamp head out in front. |
| Vault Louse | *Dungeon Master* · Rockpile | Armour takes up most of the creature's visible mass. | Rows of vault stones taper into pointed side plates above the feet. The broad front palps emerge from the lowest arch. |

### Winged and suspended beasts

| Beast | Reference creature | Feature in the reference | What the player sees in the ward |
|---|---|---|---|
| Window Moth | *Dungeon Master* · Giant Wasp | Broad wings reveal a small airborne attacker. | A red lancet-shaped pane sits between the forewing spars. Comb antennae bracket the candle face below the volley wing. |
| Peal Bat | *Dungeon Master* · Wizard Eye | An airborne caster presents its emitter directly to the player. | A recessed mouth and two pointed nose leaves sit beneath the bell ears. Pale finger bones trace the wing membranes. |
| Pall Crane | *Bloodborne* · Carrion Crow | A scavenging bird threatens with its beak. | The crane extends a long brass probe over a stretched throat pouch. A small crest makes changes in its aim visible. |
| Chasuble Ray | *Dungeon Master* · Couatl | A wide wing contour frames an airborne serpent's head. | Two rolled feeding lobes flank a horizontal volley mouth. Four pairs of gill leaves line the underside. |
| Catafalque Kite | *Bloodborne* · Carrion Crow | Dark feathers surround a forward hooked beak. | Separated funeral-fan primaries expose the bony spars. A ragged pale ruff distinguishes the head from the wing coverts. |
| Obol Wasp | *Dungeon Master* · Giant Wasp | A stinger threatens from the narrow end of a flying insect. | Two short sheath valves frame the exposed lancet. Coin pendants swing from the wing roots above it. |
| Lamp Medusa | *Dungeon Master* · Wizard Eye | A floating eye launches ranged attacks. | Twin sconces fire to either side of the shuttered pupil. Scalloped tissue and fine veins follow the glass bell above the shutters. |
| Lantern Garpike | *Dungeon Master* · Couatl | An elongated flying body can turn its head into a sudden strike. | A lantern hangs above the split fish jaw. Gill covers sweep back beneath a row of translucent dorsal rays. |

### Slithering, radial and rooted beasts

| Beast | Reference creature | Feature in the reference | What the player sees in the ward |
|---|---|---|---|
| Reliquary Snail | *Dungeon Master* · Rockpile | A heavy, compact body shelters the creature underneath. | A standing spiral rides on a scalloped mantle. Two short tasting palps reach out below the long optic tentacles. |
| Hem Threader | *Dungeon Master* · Magenta Worm | The front of a segmented body delivers the bite. | The loop rises like a needle eye. Three ivory jaw plates sit inside a rolled sucker ring, facing down the passage. |
| Ambulance Star | *Dungeon Master* · Materializer | A distinct centre draws attention among surrounding parts. | Five ray-shaped limbs carry the raised blister. Their paired tube feet remain visible under the valves during the sweep. |
| Rosary Asp | *Dungeon Master* · Couatl | A sinuous neck leads into a quick bite. | The neck rises from a beaded coil. Pale ribs trace both hood leaves, leaving the fangs visible under a brass crown. |
| Font Hydra | *Dungeon Master* · Red Dragon | A reptilian mouth threatens at both reach and spell distance. | Three eel heads emerge at unequal heights. Paired gill fans clear the central mouth used for the volley and riposte. |
| Marrow Parasol | *Dungeon Master* · Screamer | A walking plant puts an organic crown above a stalk. | Folded radial gills show beneath the cap. Three bare stilts lift the blood-red lure into the player's sightline. |
| Cistern Cantor | *Dungeon Master* · Swamp Slime | A squat wet creature attacks from across the passage. | The bullfrog's paired vocal sacs carry raised folds. Hind-foot webbing spreads behind the iron mouth grille. |
