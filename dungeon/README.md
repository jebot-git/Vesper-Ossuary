# The first descent

The descent crosses eight Gothic and Victorian floors. Each floor requires at least 100 metres of horizontal tracked walking from its entrance to its exit. Follow the brass thresholds forward and take the iron thresholds to retrace your steps. Each district has ten main-route landmarks, two three-section side loops and two variable-length gallery wings. Look for split teal keystones at junctions. The forward lintel shows the floor and station number. Follow increasing numbers to the marked descent. At a junction, the side lintel names the crossing or obstacle and the station where its loop rejoins the main route. A dispensary sign leads across to the other loop. Return arches carry station numbers too. Residents patrol every third gallery section starting with the second, the sixth main-route landmark and the middle of each side loop. Living residents are placed clear of the tracked head on entry and restore; on a very small floor they wait until there is room to appear. Reaching the final arch in the Inverted Reliquary lights a circle of eight votives and records the completed descent. [Eight districts](../review/dungeon-districts.jpg) · [Architecture](architecture.md)

## Enter the dungeon

From the repository root, build and launch the native Linux OpenXR host.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target dungeon_xr --parallel
./build/dungeon_xr --seed 137 --inventory descent.json
```

The host reads the width and depth of the runtime’s STAGE rectangle after the session gains focus. It checks the bounds again when the runtime changes its reference space. When bounds are missing, the headset opens room definition. Hold either controller above a corner and tap the trigger. Mark the other end of the same edge, then a point on the opposite edge. Inspect the outlined rectangle and tap the trigger to enter, or squeeze both grips to redraw. Optical hands use an index pinch. Menu pauses gameplay. To redefine an existing room, pause and hold both grips for 1.2 seconds. Ordinary focus changes preserve the calibrated room. Height above each corner is ignored. The game centres and rotates the tracking frame to match the rectangle. Use `--define-room` to request this explicitly, or `--playspace 2.4 3.1` to supply measured dimensions. The rectangle is centred on the floor-space origin. For LOCAL-only tracking, initialise the local origin at the measured rectangle’s centre, facing along its depth. Supply `--local-eye-height METRES` if the local origin height differs from the default 1.66 m. The desktop mirror shows the left eye.

Walking, looking around, the shoulder sack, armour and weapon holsters use the controls from the practice room. The left hand starts with the shuttered watch lantern. Press the trigger to shutter or relight a lamp. Grip at the brass hook on the side of the sack to carry the lantern there or draw it again. To change handheld lights, mount the lantern, take the incense cone or blue-salt phial from the sack, and release it near your sternum to hold it ready. Return the bag across either shoulder to reseat it. Activating a phial also prepares the dose; bring it to your mouth to drink. The pilgrim lantern also clips to the brass hook on the right of the backpack. Squeeze at the hook to mount or draw it. Its shutter setting persists, and its beam travels with the sack while both hands are free. `--lamp amber`, `salt`, `beam` or `off` selects a fresh run’s initial lighting. A loaded checkpoint restores the carried equipment and its switches. [VR controls](../player/vr-controls.md) · [Lamp and storm comparison](../review/dungeon-lighting.jpg) · [Species responses](lighting.md)

## Pause menu and save slot

Press Menu, point at a row with either controller and press its trigger. With tracked hands, point and pinch the index finger. **Floor** moves to the entrance of the previous or next district with the current inventory, or opens room definition. **Sound** adjusts the master level in 25-point steps or toggles mute. **Save** replaces the one checkpoint and **Load** restores it. The menu reports an empty slot or a failed read/write. **Quit** exits without saving further progress.

The default slot is `$XDG_STATE_HOME/vesper-ossuary/descent.json`, falling back to `~/.local/state/vesper-ossuary/descent.json`. The ordinary launch starts a fresh run. The existing `--inventory FILE` selects that path for the same slot, loads it at startup, and still writes it on ordinary window close. Choose Save before using the menu's Quit if you want to keep the current run.

## How the floor is reused

On compact floors the generator places one wide aisle or junction across the tracked rectangle, with separate doors at its edges. A one-metre short axis gives a 90 cm floor span and reserves at least 80 cm of clear passage through doorways, stairs and bridges. On narrow rectangles a corner can connect the landmark door to a patrol gallery on the longer axis, giving the resident room to appear clear of the player. At an edge portal on a narrow floor, turn back into the tracked rectangle. On a compact cloister, follow the brass corner arrow on the lintel into the next aisle. Larger rectangles can hold several lanes when there is space for all three doorways abreast. [One-metre floor plan and rendered junction](../review/one-metre-corridor.jpg)

The seed selects a sequence of turns and doglegs scaled to the available physical rectangle. The floor mesh, walkable area, doorway openings and wall segments come from the same generated path. Passing through a doorway changes the active virtual coordinate frame. A physical patch can therefore serve as a pavement, an elevated bridge and a crypt on successive visits. The transformation applies to both eyes, both hands, weapon sockets and hand lights at the same predicted display time. Stair flights derive camera elevation from distance physically walked along their treads.

In the **last main-route chamber of Cinder Pumpworks**, step into the brass pump cage and stand on the deck. It carries the tracked viewpoint and hands 2.4 metres vertically in three seconds. Step out toward the upper landing after it docks. The cage also makes the return journey. View shifts and rotations are enabled for this prototype. [Layout and traversal](../native/dungeon_layout.hpp)

The folded doorways reuse the same patch of floor, drawing on *Tea for God*. The rollers and ferry use the *Eye of the Temple* idea of choosing a physical step for where it leaves the player at the next dock. [Void Room’s generation notes](https://void-room.itch.io/tea-for-god/devlog/76304/procedural-level-generation-using-impossible-spaces) · [Eye of the Temple developer press kit](https://eyeofthetemple.com/press/sheet.php?p=eye_of_the_temple)

The side passages bring you back to a known junction, drawing on *Bloodborne*’s routes back to familiar ground. The signs show enough of the route to build a mental map, taking a cue from the gridded doors, stairs and landmarks in *Dungeon Master*. [Bloodborne producer’s notes on shortcuts](https://blog.playstation.com/2015/03/23/bloodborne-24-tips-for-survival/) · [Dungeon Master Adventurer’s Handbook maps](https://mocagh.org/ftl/dm-handbook.pdf)

The experimental `--expand-playspace` option adds 0.50 m to both horizontal dimensions used to generate the dungeon. For a 2 × 1.5 m measured room this generates a 2.5 × 2 m footprint. Walking one metre along the measured width advances the viewpoint 1.25 m, and one metre along the depth advances it 1.33 m. Both eyes, hands, equipment and standing height use their tracked offsets from that viewpoint. The option applies to measured, manually defined and preview rooms.

The checkpoint retains the seed, chamber, completion, defeated residents, pump-cage state, dropped items by chamber, champion loadout, lamp switches and weather time. Routes are regenerated for the current playspace. A wounded resident keeps its remaining health, wound stage and chamber position. A defeated resident leaves a grounded corpse. [Injury and transformation](../combat/physiology.md) Tracking reacquisition requires a fresh doorway approach.

## Long galleries and loot

Two mandatory wings each contribute at least 50 physical metres. Their length is based on the measured tracking rectangle, including the inverse walking gain in expanded mode. The planner accounts for cutting corners and crossing close to a jamb. Branch detours, elevation, the lift ride and the approach vestibules contribute no credit toward the guarantee. The floor selector remains an explicit travel shortcut.

A rotunda is built from adjoining convex floor sectors with inner and outer masonry walls and a vaulted roof. Consecutive half laps meet on the same physical tangent. The next curve is visible through the forward arch, so you can keep circling as you pass through. The central island blocks movement, sight and shots.

The generator sizes the walking aisle independently of the landmark junctions. A 2.4 × 2.4 m square can hold a rotunda. A 2 × 1.5 m rectangle instead fits four straight cloister aisles joined at right angles. A brass arrow shows which way to turn at each interior crossing. In patrol aisles, a recessed bay gives the resident room to stand clear of either entrance. Tighter footprints use bowed or straight galleries according to the available clearance. Each layout preserves tracked body and hand scale. [Compact routes and native views](../review/gallery-walks.jpg)

Dispensary chests sit in wall niches at the entrance, in the side loops and at selected gallery stops. Grip the brass latch with an empty hand to open the lid. One supply and one equipment piece or ward item fall onto the reachable floor. A defeated resident leaves one supply or coin. Grip the dropped object and stash it over a shoulder. Opened lids, cleared residents and individual loot locations persist in the single save slot. Older saves retain their landmark IDs.

Run `./build/check_dungeon_layout --distances` to see the conservative shortest-route bound and the main-route centreline length for each floor. The test measures the physical gate openings and curved collision sectors. In a cloister, it follows the whole sequence of gate openings to account for cutting inside corners. On seed 137, the first district has a 104.3 m lower bound on the rectangle and a 146.1 m lower bound on the square. Its main-route centreline measures 166.3 m on the 2 × 1.5 m rectangle and 302.6 m on the 2.4 m square, where walking near the inner rail shortens each lap.

Short resident rooms stretch the approach to a 4.8 m virtual span along the walking route. Curved galleries scale both horizontal axes to preserve their bends. Eye separation and reach remain at tracked scale. On arrival, a living resident needs at least 2.15 m of horizontal clearance from the player. The resident holds position until the player takes a physical step into the encounter or lands a hit. Stepping out of a doorway, returning through it, and restoring a checkpoint all use the same arrival protection.

Between attacks, melee residents back away and face the player before stepping back into striking range. Ranged residents leave more room for their volley. A resident can step sideways around a wall or jamb while yielding.

During melee wind-ups, bring the weapon’s guard segment within 8.1 cm of the amber bar’s midpoint and align it within 32° of the bar in either direction. On the sabre this segment runs across the crossguard. Hold the pose as the timing marks converge. A parry has no minimum swing speed. Brace weapons with a support grip using the free hand. Ordinary guardable attacks are active from frames 28–32 at 30 Hz (about 133 ms), and enemy counters from frames 20–22 (about 67 ms). Dodge chevrons signal an evade. When a guard breaks, swing within 38° of the signed counter arrow or thrust into the depth mark.

## Traversal rooms

Each floor has a moving platform on the main route and one of each type in the side loops. On the oak rollers, face the far dock and take backward steps to carry the drums forward. On the cable ferry, face across the shaft and step sideways across the boards. Stop stepping to stop the platform. Retrace the movement to return. On seed 137 in a 2 × 1.5 m playspace, each side crossing uses a 1.20 m physical path between gates and spans 4.50 m along the virtual hall. Platform travel preserves tracked hand reach and stereo separation. Only physical walking counts toward the floor distance requirement. [Five traversal rooms in a 2 × 1.5 m playspace](../review/dungeon-traversal.jpg)

The side loops also contain two of three body challenges per floor. Crouch under the striped lintel, hop over the brass sill, or grip a side-wall ladder with a free hand. Pull a rung down to lift yourself and push up to descend. With optical tracking, pinch thumb and middle finger to grip. A checkpoint remembers which side of an obstacle you reached, your ladder height, and the position of the moving deck and its loose items. If tracking resumes away from the saved deck position, follow the headset's direction and distance cue to rejoin it.

## Floor-plan capacity

Run `./build/check_corridor_art --capacity` to repeat the measurements. The CPU sweep generated every active section for seeds 19, 137 and 824 at each footprint below. Landmark turns count horizontal direction changes in the original fixed sections. Curved sectors count the convex pieces in one swept gallery. Triangles count the largest static architecture batch observed, including the exterior scenery and excluding the runtime bitmap direction plates. These counts describe geometry; GPU frame time and stereo fill cost require separate measurements.

| Tracked floor (m) | Most landmark turns | Most curved sectors | Peak static triangles |
|---|---:|---:|---:|
| 1 × 2 | 2 | 0 | 6,958 |
| 2 × 1.5 | 2 | 0 | 6,480 |
| 2.4 × 2.4 | 2 | 18 | 6,644 |
| 4 × 4 | 2 | 18 | 6,818 |
| 5 × 5 | 5 | 18 | 7,178 |
| 8 × 8 | 5 | 23 | 9,326 |

Each seed yielded 20–23 independent cycles across the eight districts (unique undirected edges minus sections plus one). Compact floors can support longer routes and additional loops by connecting more sections over successive portal crossings. A second side door or four-way junction requires replacing the single optional branch with a collection and updating door crossing, wayfinding and reverse traversal together. New sections also need stable checkpoint IDs. A true overpass needs a vertical layer in collision queries: the current floor lookup selects a height from X and Z alone.

## Review and verification

```sh
ctest --test-dir build --output-on-failure
SDL_VIDEODRIVER=offscreen ./build/dungeon_xr --preview /tmp/chancel.png --chamber 13 --playspace 4 4 --lamp salt
```

Landmark indices for review run from zero through 127. Higher IDs identify generated wing passages and depend on the measured floor. For a seed-137 half lap, use `--chamber 144 --playspace 5 5`. The preview uses the same renderer, room geometry, lighting and animated denizens as the headset executable. `--view-fraction` positions the camera along the generated route, `--look-yaw` and `--look-pitch` take degrees, and `--time` advances the simulation in seconds. Run `python3 tools/render_dungeon_gallery.py --walks` to draw the native planner’s tracked paths alongside the corresponding in-game views. The layout tests walk every chamber in both directions across multiple measured rectangles and seeds. The integrated check exercises the carried lights, a defeated resident, the moving cage and checkpoint restoration.
