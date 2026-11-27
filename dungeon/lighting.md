# Light and detection

A player carrying an incense cone casts a small amber pool. The blue salt in a mercy phial illuminates a wider circle around its bearer. A pilgrim lantern projects a pale inspection beam along the tracked grip. Its 25-degree outer half-angle borrows the Mecha Hack XR searchlight. Each hand can carry a separate light. Clipping the pilgrim lantern to the sack frees its hand and points its beam forward when worn. Drawing the sack brings the light with it, and enemies respond to the mounted beam. A fixture or carried source illuminates nearby surfaces according to distance and, for the lantern and windows, direction.

| Hand source | Clear-air reach | Shape | What to watch for |
|---|---:|---|---|
| Tallow incense cone | 2.1 m | Amber area light | Draws the Hearth Chimera and repels the Bridle Hound. Damp air in the Flooded Chancel shortens its reach to 1.39 m. |
| Blue-salt phial | 3.0 m | Cyan area light | Draws the Salter of Names and repels the Hearth Chimera. Its pool reaches 4.02 m in the Flooded Chancel and 2.01 m in the Inverted Reliquary. |
| Shuttered watch lantern | 5.8 m | Warm-white forward cone | Draws the Window Moth and makes the wielder visible to the Warden in the beam. Soot in the Cinder Pumpworks limits its reach to 3.54 m. |

## Districts

| District | Atmosphere | Resident | Attraction | Deterrent |
|---|---|---|---|---|
| Quarantine Close | Semi-lit warm-grey street haze | Bridle Hound | Blue salt | Tallow |
| Anatomical Theatre | Cold green, dim, clear air | Ink Surgeon | Blue salt | Watch beam |
| Cinder Pumpworks | Dense copper-brown soot | Hearth Chimera | Tallow | Blue salt |
| Winter Conservatory | Semi-lit green, damp glass and storm exposure | Window Moth | All three sources, especially the watch beam | — |
| Flooded Chancel | Dim blue mist | Salter of Names | Blue salt | Watch beam |
| Astral Scriptorium | Violet, relatively clear air | Lamp Medusa | Tallow | Blue salt |
| Mourning Viaduct | Cool open-air fog and strongest storm illumination | Warden | Pursues exposed bearers | — |
| Inverted Reliquary | Dark violet, underground, isolated from storms | Vesper Astronomer | Watch beam and tallow | Blue salt |

Windows cast a broad inward lobe. Entrances and exits can frame a silhouette against it. Sconces cast fluctuating amber light over 2.75 metres, gas jets cast blue-green over 3.5 metres, and embers cast deep red over 3 metres. District fog follows exponential attenuation with eye-to-surface distance. The source gains and ranges use dungeon metres. [Lighting implementation](../native/dungeon_light.hpp)

Exterior storms reuse Iron Soldier XR’s seeded 17-second strike interval. The leading 100 milliseconds open the visibility range. A half-strength 100 ms afterglow restores the fog gradually. District exposure determines the amount of visibility gained, with the viaduct briefly clear and the buried reliquary retaining its ordinary fog. A single phase drives both eyes and the resident. [Iron Soldier XR weather clock](../../Iron-Soldier-XR/src/environment.cpp) · [Mecha Hack XR searchlight and visibility](../../Mecha-Hack-XR/src/searchlight.cpp)

## Perception and motion

The resident samples light at the player and tests whether a held emitter reaches its own eyes. The strongest species-specific cue can produce investigative movement toward the source or a recoil away from it. Illumination also increases the distance at which the resident can recognize and pursue its bearer. A sight-line test gates new reactions. After a brief loss of sight it can search the last seen position. As the memory expires it returns to idle. This prototype uses bounded analytic lights and fog. Moving lights do not produce per-pixel cast shadows.

District residents use their original rigid skeletons and meshes. Each gait blends the authored idle and advance loops sampled at 30 Hz. The Warden supplies the corresponding vigil and procession loops. The cooker resolves glTF node transforms and inverse binds and records one bone index per rendered triangle corner. Native playback transforms the existing textured vertices with the sampled pose and the actor's current world transform. [Motion cooker](../tools/cook_dungeon_motion.py) · [Native sampler](../native/dungeon_motion.hpp)

The native run check drives pose and trigger samples through the full OpenXR scene simulation. It stashes the starting lantern, latches a salt phial from the physical backpack, tests emitter position and direction after chart rotations, rides the pump cage, walks the landmarks and measured galleries on the main route through all eight districts, and reloads both an in-progress visit and a finished descent. A second trace shoots the first Bridle Hound and checks that its chamber stays cleared across a save. [Integration check](../native/check_dungeon_run.cpp)

The desktop dungeon renderer samples the shared ward ORM atlas as linear data. Roughness controls the width and strength of the highlight, while metalness tints it toward the surface colour. Eye and lamp positions determine where highlights appear on wet tissue, glazed shell and metal. The highlight follows the same lamp cone, falloff and fog as the diffuse colour, before the five-bit display conversion.
