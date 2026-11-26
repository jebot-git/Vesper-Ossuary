# Architecture of the first descent

Each district occupies three chambers. The chart supplies the traversable floor, both doorway planes, exposed edges and stair gradient. The architecture follows those measurements in metres. A small tracking rectangle therefore produces a short turning path through a much larger virtual building. An enamel tablet on the exit jamb gives the Roman district number; one to three studs identify its chamber. Three brass arrows mark the advancing threshold. A dark iron arch marks the way back.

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

The depth beneath each walkable deck, layered skyline, clerestory openings and broken greenhouse panes are geometry. Tread lines follow the generated rise. Floor-joint textures, embossed borders, wood grain and leaded glazing share one 512 × 512 atlas. The openings, ironwork and principal landmarks hold their silhouettes under dim light. Selected pane groups and street fittings supply the positions for the simulated light pools. [Room assembly](../native/dungeon_art.hpp) · [Atlas recipe](../tools/build_dungeon_textures.py)

The gallery captures all eight districts through the production renderer at 4 × 4 m and seed 137. The Mourning Viaduct exposure catches a lightning flash. Recreate it with `python3 tools/render_dungeon_gallery.py` after building `dungeon_xr`. [Eight district views](../review/dungeon-districts.jpg)

Regenerate the architectural texture with `python3 tools/build_dungeon_textures.py` from the repository root. The native room builder creates geometry directly from the current layout and binds the shared atlas as a single static batch on chamber entry.
