# Tracked player weapon actions

Each of the 65 entries in the [player action manifest](player-weapons.json) names its shipping GLB, grip style, contacts, actions and effect bindings. The 33 melee weapons have a strike, guard impact and counter, giving 99 clips. The 32 ranged weapons have fire, intercept, riposte and rearm, giving 128 clips. The clip clock runs at 30 Hz. Sample tracking and collision on the simulation clock, including between clip frames.

## Ownership and contacts

Place the primary grip at its tracked hand pose. For a supported two-hand hold, align the local grip-to-support vector with the direction between the hands and preserve the primary hand’s roll about that axis. Keep the primary pivot fixed. On support-hand release use the primary pose again. The same contact transforms serve either controller. A left-handed grip pose can carry the original asset without reflecting its geometry. Start a fresh motion history on equip, regrip, recenter, tracking loss or a discontinuous pose change.

The GLB mesh’s `extras.vesperCombat` and the manifest’s `contacts` use grip-local metres. Transform a point with the held weapon's rotation and translation, and a direction with rotation alone. Use the post-grip transform on the same tick for collision, the primary sight axis and the effects. The internal clip supplies motion to the articulated fittings. The player's tracked stroke carries the attack across the dungeon square.

## Melee exchange

| Input and result | Playback |
|---|---|
| A fresh deliberate stroke crosses the weapon's travel and speed thresholds | Start `strike` and attach the family’s effect to the strike disk. Apply guard pressure on a swept contact. |
| An incoming blockable contact meets the tracked guard at the requested angle | Start `guard_impact` once and put the parry spark at the computed intersection. |
| During an enemy guard-break opening, a fresh stroke crosses the requested counter mark | Start `counter` for the opening stroke. Consume the mark and emit the counter flare when its swept disk hits in the required direction. |

Take the strike disk’s centre and normal from `strikeFace`. Retain a short history of timestamped centres and evaluate displacement from the quiet start, or the oldest continuous sample within `strokeSampleWindowSeconds`. Measure speed over that interval. Accumulate the pending path until the stroke qualifies so a low-frequency update can still detect its contact. Sweep the oriented disk between poses and test the swept path against enemy volumes. Subdivide rotational travel on long weapons so their arcs follow the tracked hands. Mark each target once per stroke. A continuous hold against a volume produces one contact. Arm the next stroke once speed stays below `resetSpeedMps` for `resetQuietSeconds`. These defaults permit short wrist-led gestures and are tunable for seated play.

The 18 cm Sexton’s Knocker uses the knuckle threshold, 5 cm of continuous travel. The 1.35 m Last Processional uses a 10.5 cm point threshold measured at its forward taper. Requiem Crook tracks its curved end and Iron Psalter tracks its gilded spine. A counter also compares the stroke direction with the encounter’s signed mark direction using `counterMarkToleranceDeg`. The exposed target and its timing come from the enemy's stagger profile. For a guard break, read the sequence in the held weapon’s counter action. Show the first glyph at the posed weak point. Look up its preset in `actionSets.melee.markEffects` and its signed vector in `markDirections`. A planar mark uses the arrow, drawn pointing right at zero rotation. Rotate it in the shared head-centre view plane toward the signed vector expressed in encounter right and up. An inward mark uses the separate camera-facing tunnel glyph for travel toward the target. Both presets are 0.32 m across. Keep the glyph attached until the mark resolves or the opening closes. On a melee guard break, play stagger into frame 12 and hold that exposed pose for the sequence. Allow 0.85 s per mark from its reveal. Advance one mark per confirmed contact. The final mark, a missed deadline, or an interrupted encounter ends the opening and resumes the enemy’s stagger recovery. For example, a sabre reads a descending diagonal, a rising diagonal and a lateral mark.

For a guard, sweep a capsule of `guardContactRadiusM` about the tracked `guardSegment` against the incoming contact during the enemy's active frames. Compare the segment's axis with the enemy’s authored `guardAxis` in world coordinates. Use the absolute dot product so a line can be presented with either end up. The block response checks the enemy's `response`, the angle and an actual intersection before consuming the contact. A tackle retains its dodge response. [Enemy attack contract](README.md)

The GLB strike accent falls at frame 6, the parry accent at frame 2 and the counter accent at frame 7. The simulation resolves impacts when the tracked objects meet. An animation accent can occur while the weapon is still in free space.

## Ranged exchange

| Event | State and timing |
|---|---|
| Trigger edge while ready | Start `fire`. At frame 3 sample the current return socket, emit the family’s release effect and spawn its ordinary projectile. |
| The interception disk catches a marked bolt | Consume that world projectile atomically, award one charge and immediately start the source enemy’s stagger. Play `intercept` with the capture accent at frame 2. Hold the clip at its charged pose in frames 6–12 while the player aims. |
| Trigger edge while charged | Reserve the charge and start `riposte`. At frame 4 release one ivory return from the current socket along its current direction. |
| Fire or riposte clip finishes | Start `rearm`. The fitting seats and its effect fires at frame 18. Return to ready at frame 24. |

Sample the incoming bolt and the moving `interceptDisk` across the same simulation step. For an approaching sphere, require its relative velocity to face into the disk’s front normal within `incomingFaceMaxAngleDeg`. Sweep against the finite disk, including its rim, using the enemy projectile’s collision radius. Continuous collision avoids losing a catch when the sphere crosses the entire plane in one update. A catch can interrupt ordinary fire or rearm. Entering it cancels pending frame events, while previously released bolts continue in world space. A charged weapon cannot accumulate a second catch. A held trigger needs a fresh edge to spend the charge.

At a normal release, use the ordinary projectile assigned to the weapon’s family. It follows the sampled forward axis and tests swept contacts against cover and exposed weak points. The rifle's choir lance and the crossbow's votive quarrel travel at different speeds. An ordinary shot can damage an exposed weak point. Opening a riposte window requires an interception. Retire a projectile on first impact or at its maximum range.

The earned return uses the enemy pack’s shared radius and 8 m/s flight speed. A catch reserves the source's exposed weak point according to its `weakpointFrames` and `riposteHoldSeconds`. Accept the trigger while the reservation is live, sample the current socket at release and test the posed weak point at impact. A stale reservation or missed shot spends the charge. Consume the return on impact with cover, on a valid weak-point hit or at its range limit. An expired charge, tracking loss or unequip clears its pending release. Source enemy death clears its reservation. [Projectile and weak-point timing](README.md)

## Frame events and effects

`clip_frame` events fire on first crossing within the current action instance. If one tick crosses several frames, dispatch in frame order, sampling the interpolated tracked pose at the release time. Emit the projectile and its release cue from that same transform. Use a monotonically increasing action-instance ID so an interrupted action drops its queued events and an already-dispatched event cannot replay. A synchronous gameplay event such as `block_confirmed` has no clip frame. Dispatch it from the accepted interaction once.

Weapon-family effects and ordinary shots reference the `player` pack. Charged return geometry and its weak-point impact reference the `combat` pack, matching the enemy volley. The manifest maps each pack key to its JSON. Read burst counts and atlas rectangles from the corresponding preset. Space motion and particle ages advance once for both eyes. [Player effects](../effects/player.json) · [Enemy effects](../effects/combat.json)

Regenerate with `python3 tools/build_player_attacks.py` after exporting weapons. Run `python3 tools/build_player_attacks.py --check` to compare the published manifest against the GLB contacts, named clips, clip durations and effect packs. The authoring defaults need real-controller testing for comfort, reach and encounter timing.

The sabre, greatsword, rapier, dirk and shears roll about their authored hilt axis when held. The grip rotation in the player weapon manifest applies to the visible blade, strike face, guard segment and support socket together. On the Sainted Sabre, the convex cutting edge faces forward from either controller. The blade curves back toward its point.
