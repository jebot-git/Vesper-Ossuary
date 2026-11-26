# The first descent

The first playable stage is a 128-section descent through eight original Gothic and Victorian districts. Follow the brass thresholds forward and take the iron thresholds to retrace your steps. Each district has ten main-route sections and two three-section side loops. Look for split teal keystones at junctions. The resident occupies the sixth main-route section. Living residents are placed clear of the tracked head on entry and restore; on a very small floor they wait until there is room to appear. Reaching the final arch in the Inverted Reliquary lights a circle of eight votives and records the completed descent. [Eight districts](../review/dungeon-districts.jpg) · [Architecture](architecture.md)

## Enter the dungeon

From the repository root, build and launch the native Linux OpenXR host.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target dungeon_xr --parallel
./build/dungeon_xr --seed 137 --inventory descent.json
```

The host reads the width and depth of the runtime’s STAGE rectangle after the session gains focus. It checks the bounds again when the runtime changes its reference space. When bounds are missing, the headset opens room definition. Hold either controller above a corner and tap the trigger. Mark the other end of the same edge, then a point on the opposite edge. Inspect the outlined rectangle and tap the trigger to enter, or squeeze both grips to redraw. Optical hands use an index pinch. Menu pauses gameplay. To redefine an existing room, pause and hold both grips for 1.2 seconds. Ordinary focus changes preserve the calibrated room. Height above each corner is ignored. The game centres and rotates the tracking frame to match the rectangle. Use `--define-room` to request this explicitly, or `--playspace 2.4 3.1` to supply measured dimensions. The rectangle is centred on the floor-space origin. For LOCAL-only tracking, initialise the local origin at the measured rectangle’s centre, facing along its depth. Supply `--local-eye-height METRES` if the local origin height differs from the default 1.66 m. The desktop mirror shows the left eye.

Walking, looking around, the shoulder sack, armour and weapon holsters use the controls from the practice room. The left hand starts with the shuttered watch lantern. Press the trigger to shutter or relight a lamp. To change lamps, stash the held item over a shoulder, take the incense cone or blue-salt phial from the sack, and release it near your sternum to hold it ready. Return the bag across either shoulder to reseat it. Activating a phial also prepares the dose; bring it to your mouth to drink. Both hands can carry working lights. `--lamp amber`, `salt`, `beam` or `off` selects a fresh run’s initial lighting. A loaded checkpoint restores the carried equipment and its switches. [VR controls](../player/vr-controls.md) · [Lamp and storm comparison](../review/dungeon-lighting.jpg) · [Species responses](lighting.md)

## Pause menu and save slot

Press Menu, point at a row with either controller and press its trigger. With tracked hands, point and pinch the index finger. **Floor** moves to the entrance of the previous or next district with the current inventory, or opens room definition. **Sound** adjusts the master level in 25-point steps or toggles mute. **Save** replaces the one checkpoint and **Load** restores it. The menu reports an empty slot or a failed read/write. **Quit** exits without saving further progress.

The default slot is `$XDG_STATE_HOME/vesper-ossuary/descent.json`, falling back to `~/.local/state/vesper-ossuary/descent.json`. The ordinary launch starts a fresh run. The existing `--inventory FILE` selects that path for the same slot, loads it at startup, and still writes it on ordinary window close. Choose Save before using the menu's Quit if you want to keep the current run.

## How the floor is reused

On compact floors the generator places one wide aisle or junction across the tracked rectangle, with separate doors at its edges. A one-metre short axis gives a 90 cm floor span and reserves at least 80 cm of clear passage through doorways, stairs and bridges. At an edge portal, turn back into the tracked floor to follow the next section. Larger rectangles can hold several lanes when there is space for all three doorways abreast. [One-metre floor plan and rendered junction](../review/one-metre-corridor.jpg)

The seed selects a sequence of turns and doglegs scaled to the available physical rectangle. The floor mesh, walkable area, doorway openings and wall segments come from the same generated path. Passing through a doorway changes the active virtual coordinate frame. A physical patch can therefore serve as a pavement, an elevated bridge and a crypt on successive visits. The transformation applies to both eyes, both hands, weapon sockets and hand lights at the same predicted display time. Stair flights derive camera elevation from distance physically walked along their treads.

In the **last main-route chamber of Cinder Pumpworks**, step into the brass pump cage and stand on the deck. It carries the tracked viewpoint and hands 2.4 metres vertically in three seconds. Step out toward the upper landing after it docks. The cage also makes the return journey. View shifts and rotations are enabled for this prototype. [Layout and traversal](../native/dungeon_layout.hpp)

The procedural doorway placement draws on *Tea for God*’s reuse of bounded floor space. The cage uses the physical boarding and world-relative platform movement explored in *Eye of the Temple*. [Void Room’s generation notes](https://void-room.itch.io/tea-for-god/devlog/76304/procedural-level-generation-using-impossible-spaces) · [Eye of the Temple developer press kit](https://eyeofthetemple.com/press/sheet.php?p=eye_of_the_temple)

The experimental `--expand-playspace` option adds 0.50 m to both horizontal dimensions used to generate the dungeon. For a 2 × 1.5 m measured room this generates a 2.5 × 2 m footprint. Walking one metre along the measured width advances the viewpoint 1.25 m, and one metre along the depth advances it 1.33 m. Both eyes, hands, equipment and standing height use their tracked offsets from that viewpoint. The option applies to measured, manually defined and preview rooms.

The checkpoint retains the seed, chamber, completion, defeated residents, pump-cage state, dropped items by chamber, champion loadout, lamp switches and weather time. Routes are regenerated for the current playspace. A wounded resident keeps its remaining health, wound stage and chamber position. A defeated resident leaves a grounded corpse. [Injury and transformation](../combat/physiology.md) Tracking reacquisition requires a fresh doorway approach.

## Floor-plan capacity

Run `./build/check_corridor_art --capacity` to repeat the measurements. The CPU sweep generated all 128 sections for seeds 19, 137 and 824 at each footprint below. Turns count horizontal direction changes on one main path. Triangles count the largest static architecture batch observed, including the exterior scenery. These counts describe geometry; GPU frame time and stereo fill cost require separate measurements.

| Tracked floor (m) | Most turns in one section | Peak static triangles |
|---|---:|---:|
| 1 × 2 | 1 | 6,010 |
| 2 × 1.5 | 1 | 6,050 |
| 4 × 4 | 1 | 6,520 |
| 5 × 5 | 5 | 7,140 |
| 8 × 8 | 5 | 9,376 |

Each seed yielded 20–23 independent cycles across the eight districts (unique undirected edges minus sections plus one). Compact floors can support longer routes and additional loops by connecting more sections over successive portal crossings. At 5 × 5 m, several turns already fit in one section. A second side door or four-way junction requires replacing the single optional branch with a collection and updating door crossing, wayfinding and reverse traversal together. New sections also need stable checkpoint IDs. A true overpass needs a vertical layer in collision queries: the current floor lookup selects a height from X and Z alone.

## Review and verification

```sh
ctest --test-dir build --output-on-failure
SDL_VIDEODRIVER=offscreen ./build/dungeon_xr --preview /tmp/chancel.png --chamber 13 --playspace 4 4 --lamp salt
```

Chamber indices for review run from zero through 127. The preview uses the same renderer, room geometry, lighting and animated denizens as the headset executable. `--view-fraction` positions the camera along the generated route, `--look-yaw` and `--look-pitch` take degrees, and `--time` advances the simulation in seconds. The layout tests walk every chamber in both directions across multiple measured rectangles and seeds. The integrated check exercises the carried lights, a defeated resident, the moving cage and checkpoint restoration.
