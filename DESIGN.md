# Vesper Ossuary design rules

These rules govern every weapon, enemy and encounter, including the founding roster. The dungeon advances in two-metre squares. Within each square, combat uses continuous hand positions, orientations and motion in world space.

## Melee combat

Every melee encounter follows the *Until You Fall* rhythm of reading an attack, meeting it with a directional defense, breaking guard and exploiting the opening. [Schell Games’ combat overview](https://schellgames.com/games/until-you-fall)

- An enemy's wind-up shows the incoming attack direction. The player moves and angles the held weapon to meet the indicated guard in time. Attacks that call for a dodge have their own recognizable tell.
- During openings, deliberate swings wear down the enemy’s guard. When guard breaks, expose a short sequence of directional strike opportunities. Judge each stroke by its tracked path through the opening. Recovery returns the enemy to guard and starts the next exchange.
- A fork, hammer and blade can differ in reach, guard pressure and strike arcs. Each still needs a readable guard pose and a deliberate counterstroke. Give a successful block and a guard break distinct sounds and visible reactions.

## Ranged combat

Every ranged encounter combines **enemy danmaku, player interception and an aimed riposte against a weak point**. Design the incoming pattern and the player's answer together.

- Draw live projectiles as large animated sprites centred on their colliders. Give catchable, dodge-only and returned shots distinct silhouettes that remain readable in grayscale. Use the shared head centre to orient both eyes’ views.
- Enemies fire authored spatial patterns. For each volley, define its emitter, tell, projectile paths, openings and recovery beat. A player looking down a dungeon lane must be able to read the pattern in stereo and see which projectiles can be intercepted.
- Give every ranged weapon a tracked firing direction and a way to intercept an incoming projectile. A well-timed interception creates a riposte opportunity. The player aims the return at an exposed weak point. Distinguish interception, a successful return and a weak-point hit through motion and sound.
- Bind weak points to identifiable anatomy or moving parts. Show when they open and close. For example, the Last Visitor could unfold its arms, exposing the pendulum between two fans of bolts. A player could intercept a marked bolt and return it through that gap before the arms close.

## Six-degree-of-freedom weapons

Design every weapon around a tracked grip. All three positional axes and all three rotational axes contribute to how the player presents it in space. Define the grip, striking or interception surface, and the aim or swing direction in weapon-local coordinates. A two-handed weapon also needs a support-hand contact. Buttons may release a shot or activate a held implement. Hand pose and motion determine where the action happens.

In the melee roster, vary hand placement as well as length. A forearm guard presents its broad face to an incoming blow. A reverse-grip blade clears the wrist on recovery. A two-handed shaft needs room between the hands to rotate through its block and counter. For ranged silhouettes, prefer a short pistol, shouldered rifle or transversely limbed crossbow. Keep the projectile catch and return axis visible from the primary grip. Record the contact geometry in the exported mesh’s `vesperCombat` field.

Draw weapon references from *Bloodborne*, *Dungeon Master*, *Chaos Strikes Back* and *Legend of Grimrock*. Identify the borrowed design idea in the weapon profile and give the ossuary piece its own outline and surface treatment.

Keep the weapon’s Grip joint at the tracked origin. Bake motion into the fitting that responds to the action, such as a pair of bow wings, the leaves of a fan or a sliding bellows. The game recognizes a stroke from the tracked path and resolves the guard or strike where its swept surface meets the opponent. A clip accent supplies feedback. For ranged attacks, sample the current held orientation at the actual release frame. Give counter marks a signed direction in the player’s view and give inward thrusts a distinct depth cue. [Player action contract](combat/player-weapons.md)

Review each weapon at actual scale from either hand. In a prototype, hold the head still and move the weapon through a guard, a swing, or an interception and aimed return. Confirm the contact point and audio cue follow the weapon. Tune reach and timing on PC OpenXR and standalone Quest.

## Enemy and asset direction

Base every enemy on an identifiable design from *Bloodborne*, *Dungeon Master* or *Chaos Strikes Back*. In its design brief, name the game and reference creature, the silhouette or behavior being adapted, and how it becomes an original inhabitant of the ossuary. Apply this to beasts, apparitions and bosses as well as humanoids. At one square’s distance the player should recognize the threat and see the part that signals its next action.

Stage denizens beside each other at a common scale on the two-metre grid. Vary how they carry weight, how many limbs move and what part delivers the attack. A suspended press, floor-level crawler and upright wielder should signal different threats even with the textures hidden.

Keep **all assets low-triangle**. Spend geometry on the outer contour, articulation, openings, grips and gameplay-readable weak points. Use UV-mapped textures for stitching, grain, engraving, corrosion, cracks and other surface detail. Preserve the role-specific budgets and shared atlas rules in [AGENTS.md](AGENTS.md). Check the textured asset under actual dungeon lighting from both encounter and hand-held viewing distances.

## Renderer and audio

Use Gouraud shading for dungeon architecture, enemies and items. On arches and ribs, interpolate the response to each fixture between corners and preserve hard masonry edges. Baked occlusion keeps window shadows sharp. Use broad damp highlights for exposed tissue, warm transmission for backlit thin membranes, and painted veins and bruising for close-range anatomy. Use broad lighting gradients to describe the form, painted textures for fine anatomy and wear, and emissive marks for combat information that must remain visible in darkness.

Use PSX-style shading for the playable scene. Light and fog the surfaces, then reduce display colour to five bits per channel with ordered dithering. Use nearest-filtered texels when magnifying dungeon surfaces and effect sprites.

The production game uses the **Mecha Hack XR / Iron Soldier XR C++ graphics and sound engine** for desktop and standalone Quest OpenXR. Route stereo rendering, tracked weapon placement, projectile drawing and positional audio through that engine. Place an enemy tell at the emitter, an interception at the contact and a weak-point impact at the target. Keep their timing tied to the same combat events that drive the visuals. Godot serves only the initial prototype.
