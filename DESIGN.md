# Vesper Ossuary design rules

These rules govern every weapon, enemy and encounter, including the founding roster. The dungeon advances in two-metre squares. Within each square, combat uses continuous hand positions, orientations and motion in world space.

## Melee combat

Stage fights as a sequence of physical exchanges. *Batman: Arkham Shadow* informs turn-taking between attackers, *Pistol Whip* informs the spacing of threats across a beat, and *Hellsweeper VR* informs switching between a blade, a firearm and an empty casting hand. The player can move, aim and strike freely throughout the phrase.

In the rhythm prototype the Vesper recording supplies the clock. Stage a lead resident and two flankers together. Let one flanker take over a lead attack on a musical accent and show the threatened space before contact. Reserve the next scored action after a guard or catch for the reply. Give a polearm swing or rifle shot an extra recovery slot. Mark the required anatomical region on its animated surface. Mix firearm and blade challenges when both are drawn, and keep the casting hand independent of the chart. Between attack beats, carry the player to striking positions around the group by teleport, zoom, backflip and cartwheel. Hold each landing for the exchange. The recording drives the fight even when the player stands still. On retreat or the last kill, restore the exploration pose and resume tracked walking. [Soundtrack and charts](audio/rhythm/README.md)

In classic combat a resident claims the next available beat, shows the required defence and commits after at least two beats of warning. The directional block rail, signed cut mark, depth mark for a thrust and paired dodge arrows are the common visual vocabulary. Place the next attacker on a readable bearing and leave time to answer an opening before another resident takes over.

- An enemy's wind-up shows the incoming attack direction. The player moves and angles the held weapon to meet the indicated guard in time. Attacks that call for a dodge have their own recognizable tell.
- During openings, deliberate swings wear down the enemy’s guard. When guard breaks, expose a short sequence of directional strike opportunities. Judge each stroke by its tracked path through the opening. Recovery returns the enemy to guard and starts the next exchange.
- A fork, hammer and blade can differ in reach, guard pressure and strike arcs. Each still needs a readable guard pose and a deliberate counterstroke. Give a successful block and a guard break distinct sounds and visible reactions.

## Ranged combat

Every ranged encounter combines **enemy danmaku, player interception and an aimed riposte against a weak point**. Design the incoming pattern and the player's answer together.

- Draw projectiles as solid world-space marks centred on their colliders. A catchable bolt has a clear opening when it approaches head-on. A hazardous shot crosses that opening. A returned shot points back down its flight path. Leave space between the edges for the player to see the target behind them.
- Enemies fire authored spatial patterns. For each volley, define its emitter, tell, projectile paths, openings and recovery beat. A player looking down a dungeon lane must be able to read the pattern in stereo and see which projectiles can be intercepted.
- Give every ranged weapon a tracked firing direction and a way to intercept an incoming projectile. Braced melee surfaces can stop either type of shot. A committed stroke sends a marked projectile back toward its caster. A ranged interception chambers a fresh round and creates a riposte opportunity. The player aims the return at an exposed weak point. Distinguish interception, a successful return and a weak-point hit through motion and sound.
- Bind weak points to identifiable anatomy or moving parts. Show when they open and close. For example, the Last Visitor could unfold its arms, exposing the pendulum between two fans of bolts. A player could intercept a marked bolt and return it through that gap before the arms close.

## Six-degree-of-freedom weapons

The playable weapon archetypes are one-handed swords and pistols, plus two-handed polearms and lever-action rifles. The default exchange pairs a sword with a pistol, or keeps the other hand empty to draw spell runes. Both pairings must work with either hand leading. Define the grip, guard surface, contact point and release direction in weapon-local coordinates. The trigger releases a shot or activates a held implement. Hand pose and motion determine the direction of a guard, strike or riposte.

The default roster contains six swords, six polearms, six pistols, six lever-action rifles and six four-piece armour sets. Each suit's torso carries two visible pockets that increase available inventory space when worn. Preserve the pocket count and attachment points when fitting a new mesh.

Standard pistols open or close their cylinder with a sideways weapon-hand flick or a trigger-held free-hand drag; opening preserves loaded rounds. Optional HD Condemned Visage and Vesper Bellows instead load at the muzzle. The rifle loads at its side port; with an empty chamber, a braced player holds the weapon-hand trigger and moves that hand down and back to cycle the lever, then releases the trigger before firing. Show coloured ammunition glyphs on both sides. While reloading, show the selected round between thumb and index finger. Give ball, heavy, cinder, bile and aether rounds different silhouettes as well as different tip colours.

Polearms require both grips for controlled attacks. Long fluid strokes cause damage, broad around-body or overhead sweeps deplete guard only, and a front spin blocks incoming projectiles only.

Vary sword guard, reach and balance. The sabre must present a readable edge during a cut, and the rapier tip must track the hand through a thrust. The pistol should leave the sword hand's guard and the enemy's attack cue visible. Keep the projectile catch and return axis visible from the grip. Record the contact geometry in the exported mesh’s `vesperCombat` field.

Draw weapon references from *Bloodborne*, *Dungeon Master*, *Chaos Strikes Back* and *Legend of Grimrock*. Identify the borrowed design idea in the weapon profile and give the ossuary piece its own outline and surface treatment.

Keep the weapon’s Grip joint at the tracked origin. Bake motion into the fitting that responds to the action, such as a pair of bow wings, the leaves of a fan or a sliding bellows. The game recognizes a stroke from the tracked path and resolves the guard or strike where its swept surface meets the opponent. A clip accent supplies feedback. For ranged attacks, sample the current held orientation at the actual release frame. Give counter marks a signed direction in the player’s view and give inward thrusts a distinct depth cue. [Player action contract](combat/player-weapons.md)

Review each weapon at actual scale from either hand. Pair it with a weapon in the opposite hand, then holster the sidearm and cast with that hand. Check guard clearance, sightline, reach, rune tracing and the location of hit sounds in those poses on PC OpenXR and standalone Quest.

## Enemy and asset direction

Base every enemy on an identifiable design from *Bloodborne*, *Dungeon Master* or *Chaos Strikes Back*. In its design brief, name the game and reference creature, the silhouette or behavior being adapted, and how it becomes an original inhabitant of the ossuary. Apply this to beasts, apparitions and bosses as well as humanoids. At one square’s distance the player should recognize the threat and see the part that signals its next action.

Stage denizens beside each other at a common scale on the two-metre grid. Vary how they carry weight, how many limbs move and what part delivers the attack. A suspended press, floor-level crawler and upright wielder should signal different threats even with the textures hidden.

Keep **all assets low-triangle**. Spend geometry on the outer contour, articulation, openings, grips and gameplay-readable weak points. Use UV-mapped textures for stitching, grain, engraving, corrosion, cracks and other surface detail. Preserve the role-specific budgets and shared atlas rules in [AGENTS.md](AGENTS.md). Check the textured asset under actual dungeon lighting from both encounter and hand-held viewing distances.

## Angular modeling

Build visible forms from cut planes, tapered triangular or rectangular beams, wedges and mitred frames. Heads, joints, limbs, eyes and fittings should read as angular shapes from the side as well as the front. Use a painted glint, pupil or crease for small detail. Avoid sphere, cylinder, cone and torus primitives and smoothly revolved or subdivided silhouettes. Preserve hard edges at changes of plane through export and animation. Apply the same rule to visible source-derived meshes while preserving the scale, equipment fit and encounter cues of the original design.

## Renderer and audio

Use Gouraud shading for dungeon architecture, enemies and items. On arches and ribs, interpolate the response to each fixture between corners and preserve hard masonry edges. Baked occlusion keeps window shadows sharp. Use broad damp highlights for exposed tissue, warm transmission for backlit thin membranes, and painted veins and bruising for close-range anatomy. Use broad lighting gradients to describe the form, painted textures for fine anatomy and wear, and emissive marks for combat information that must remain visible in darkness.

Assign tissue, membrane and wet-eye treatments per triangle. The native mesh cook reads the source material, skin joint and, for shared swatches, the shape of the connected surface. Eyes receive the broad highlight while retaining their pupil colour. Armour, handled gear and bare hands use their authored surface finish. Rebuild the catalogue with `python3 tools/cook_controls.py`. The [coverage file](review/gouraud-coverage.json) lists triangle counts for every rest mesh. Compare eligible assets with the native renderer using `python3 tools/render_gouraud_roster.py`.

Keep editable quad loops around exposed ribs, hinged jaws and other silhouettes that need repeated fitting. Count triangles after GLB export when setting the runtime budget. Vesper requests an OpenGL 3.3 core context on desktop and OpenGL ES 3.2 on Quest. Both use triangle lists. Neither context exposes a quad primitive for this draw path. The native skin and injury cookers bind moving surfaces to the resulting triangle corners, so retain the same triangulation across the mesh, motion and wound archives. An indexed triangle batch would need to preserve hard normals, UV seams and per-corner tissue treatments. [Desktop OpenGL core specification](https://registry.khronos.org/OpenGL/specs/gl/glspec33.core.pdf) · [OpenGL ES 3.2 specification](https://registry.khronos.org/OpenGL/specs/es/3.2/es_spec_3.2.pdf)

Use PSX-style shading for the playable scene. Light and fog the surfaces, then reduce display colour to five bits per channel with ordered dithering. Use nearest-filtered texels when magnifying dungeon surfaces.

The production game uses the **Mecha Hack XR / Iron Soldier XR C++ graphics and sound engine** for desktop and standalone Quest OpenXR. Route stereo rendering, tracked weapon placement, projectile drawing and positional audio through that engine. Place an enemy tell at the emitter, an interception at the contact and a weak-point impact at the target. Keep their timing tied to the same combat events that drive the visuals. Godot serves only the initial prototype.
