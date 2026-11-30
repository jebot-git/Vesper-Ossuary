# Architecture of the first descent

Each district has sixteen fixed landmarks and two measured gallery wings. Curved galleries use a swept floor strip shared by rendering and collision. Successive rotunda halves wrap around an impassable central island. The chart’s floor union determines the interior of every corridor, stair, landing and junction. Walls follow its collision edges from the floor to the vault. They mask the next aisle around a corner. Higher window openings on the outer edges frame the district landmarks. Window glass, sills and reveals sit in real apertures.

The room builder keeps the inner wall face on the collision edge and builds the masonry outward. A typical wall is 18 cm thick. Opposing walls share the available solid space where two aisles run close together. Mitred corners join consecutive edges, while coping, exposed ends and the returns around window openings show the depth of the wall. The same builder supplies the room seen through each doorway.

At a district crossing, a straight landing can give up a shallow strip on either side of its opening to form masonry shoulders. The generator keeps those shoulders outside the authored walking lanes. The portal then uses the same opening from both rooms. A stone or timber jamb extends 20 cm into each room that can accommodate it. When a route turns close to the doorway, the jamb can take its depth from the straight side alone. Both room passes draw the return, including when viewed at a grazing angle.

The stone vault rises with distance from the nearest solid edge. Its ridge forks over a junction and meets the eaves on the adjacent landings. A continuous roof over the pump cage clears its upper stop. Stair treads follow the collision ramp. Iron parapets carry the sidewall on a bridge.

Follow the brass chevrons to advance or return through the iron arch. A branching passage has a teal split keystone. Lit signs identify the floor, forward station, return and side passages. Paired oak doors retract into the jambs as the player approaches a folded doorway; a continuous rotunda doorway looks into the incoming half of the same ring. Four bays in the outer rotunda wall frame the district skyline above a one-metre stone sill. The inner wall screens the opposite aisle, and the bays occupy the same physical positions as each successive half loads. Exterior scenery is clipped outside the occupied architectural volume so that a suspended fitting or an observation bench cannot cross the corridor.

## Exterior walks and ruined crossings

The two-ended annex in each district has a breach in the masonry. A tracked hop crosses the sill to an exterior landing 38 cm above the approach. The return trip crosses the same breach. The roof walk and intervening galleries remain in the same dungeon district. Low parapets leave the distant skyline visible from the walking route. An adjoining doorway draws that destination’s parapets and skyline with its own atmospheric depth.

Stone voussoirs project from the door face so the arch reads in profile. Overhead braces follow the shared opening between both rooms. District furniture, including monuments, iron signs, drains, cloches and suspended votives, is built in the scenery beyond the walking chart. Traps are part of the traversable route and have their own moving meshes. A shifting deck, collapsing deck or narrow ledge occupies a cutout in the paving with masonry sides and a visible bottom.

| District | Landmark seen from the approach | Construction and light |
|---|---|---|
| Quarantine Close | A row of steep gabled isolation houses under chimney pots | Soot-red clinker, weathered lintels, a projecting brass sign and projecting leaded oriels |
| Anatomical Theatre | Concentric observation benches around the demonstration aisle | Green-white glazed tile, dark oak seating, a marble operating slab and a suspended six-shade gas fitting |
| Cinder Pumpworks | Twin riveted horizontal boilers flank a spoked drive wheel | Grated furnace doors, oxidised return pipes, dark iron plating and a high factory clerestory |
| Winter Conservatory | Pitched glass over a double row of crooked botanical specimens | Verdigris ribs, missing glazing panels, leaded green diamonds and stone planting urns |
| Flooded Chancel | Three choir bays rise behind a six-lobed tracery wheel | Ribbed arches, long marble columns descending through blue-green water and open metal rails |
| Astral Scriptorium | A brass armillary hangs between tiers of books | Different-height leather spines, gilt bands, a blue celestial light and dark oak boards |
| Mourning Viaduct | Two arcades carry the distant aqueduct across an open depression | Octagonal stone pinnacles, skyline chimneys, repeated iron parapets and a gas sentinel |
| Inverted Reliquary | A chained eight-sided shrine suspends a red crystal over the well | Vault ribs rise from inverted capitals. Downward pinnacles frame the bridge and gold panels catch the light. |

Layered skylines, window openings, visible district fittings and broken greenhouse panes are geometry. Tread lines follow the generated rise. Floor-joint textures, embossed borders, wood grain and leaded glazing share one 512 × 512 atlas. The openings, ironwork and principal landmarks hold their silhouettes under dim light. Selected pane groups and street fittings supply the positions for the simulated light pools. [Room assembly](../native/dungeon_art.hpp) · [Atlas recipe](../tools/build_dungeon_textures.py)

The eight districts reveal their landmarks through side windows, bridged openings and doorways. [District landmark gallery](../review/dungeon-districts.jpg)

Regenerate the architectural texture with `python3 tools/build_dungeon_textures.py` from the repository root. The native room builder creates geometry directly from the current layout and binds the shared atlas as a single static batch on chamber entry.

The CPU architecture audit casts rays along both walking centrelines, through door centres, into walls and up from every floor cell. It also checks the atlas coordinates and six-fixture limit. Run `./build/check_corridor_art` from the repository root.
