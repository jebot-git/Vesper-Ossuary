# Light and detection

A player carrying an incense cone casts a small amber pool. The blue salt in a mercy phial illuminates a wider circle around its bearer. A pilgrim lantern projects a pale inspection beam along the tracked grip. Its 25-degree outer half-angle borrows the Mecha Hack XR searchlight. Each hand can carry a separate light. Clipping the pilgrim lantern to the sack frees its hand and points its beam forward when worn. Drawing the sack brings the light with it, and enemies respond to the mounted beam. A fixture or carried source illuminates nearby surfaces according to distance and, for the lantern and windows, direction.

| Hand source | Clear-air reach | Shape | What to watch for |
|---|---:|---|---|
| Tallow incense cone | 2.1 m | Amber area light | Draws the Hearth Chimera and repels the Bridle Hound. Damp air in the Flooded Chancel shortens its reach to 1.39 m. |
| Blue-salt phial | 3.0 m | Cyan area light | Draws the Salter of Names and repels the Hearth Chimera. Its pool reaches 4.02 m in the Flooded Chancel and 2.01 m in the Inverted Reliquary. |
| Shuttered watch lantern | 5.8 m | Warm-white forward cone | Draws the Window Moth and makes the wielder visible to the Warden in the beam. Soot in the Cinder Pumpworks limits its reach to 3.54 m. |

## Native renderer

The renderer computes Gouraud lighting on posed meshes and dungeon masonry. On ribs, arches, and curved stonework, each vertex carries a diffuse response to each source. Interpolation across the face lets a raking light follow the bend. Shallow bends share normals, while edges sharper than about 41° retain a crease. Surface textures, emission masks, fog and RGB555 dithering are applied per pixel. Handheld distance falloff and spot cones are evaluated per pixel on architecture so a narrow beam can cross the middle of a long wall.

Each generated chamber bakes its fixed lights on a background thread. A second set of UVs maps stone surfaces into a shadow atlas. Each fixture gets a separate channel, so a gas lamp, flickering sconce or window lit by lightning can change intensity without rebuilding the map. Live fixture lighting covers the interval before the map is ready. Changing rooms discards obsolete bake results. Bakes use up to two 256 × 256 RGB8 layers, or 384 KiB of texture storage, plus eight bytes of UVs per static vertex. [Lamp and storm comparison](../review/dungeon-lighting.jpg)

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

Deep blue-grey ambient fill leaves ribs and arches legible beyond the fixture pools. Windows project a cool inward lobe over 5.3 metres. Sconces cast amber light over 2.1 metres, gas jets cast blue-green over 3.05 metres, and embers cast deep red over 2.4 metres. The shared vertex diffuse response retains ten percent of face-on light at grazing incidence, so masonry facing a source picks up a stronger highlight than the wall running alongside it. District fog follows exponential attenuation with eye-to-surface distance. The source gains and ranges use dungeon metres. [Matched fixed-light views](../review/dungeon-chiaroscuro.jpg) · [Lighting implementation](../native/dungeon_light.hpp)

Exterior storms reuse Iron Soldier XR’s seeded 17-second strike interval. The leading 100 milliseconds open the visibility range. A half-strength 100 ms afterglow restores the fog gradually. District exposure determines the amount of visibility gained, with the viaduct briefly clear and the buried reliquary retaining its ordinary fog. A single phase drives both eyes and the resident. [Iron Soldier XR weather clock](../../Iron-Soldier-XR/src/environment.cpp) · [Mecha Hack XR searchlight and visibility](../../Mecha-Hack-XR/src/searchlight.cpp)

## Perception and motion

The resident samples light at the player and tests whether a held emitter reaches its own eyes. The strongest species-specific cue can produce investigative movement toward the source or a recoil away from it. Illumination also increases the distance at which the resident can recognize and pursue its bearer. A sight-line test gates new reactions. After a brief loss of sight it can search the last seen position. As the memory expires it returns to idle. This prototype uses bounded analytic lights and fog. Moving lights do not produce per-pixel cast shadows.

District residents use their original rigid skeletons and meshes. Each gait blends the authored idle and advance loops sampled at 30 Hz. The Warden supplies the corresponding vigil and procession loops. The cooker resolves glTF node transforms and inverse binds and records one bone index per rendered triangle corner. Native playback transforms the existing textured vertices with the sampled pose and the actor's current world transform. [Motion cooker](../tools/cook_dungeon_motion.py) · [Native sampler](../native/dungeon_motion.hpp)

The native run check drives pose and trigger samples through the full OpenXR scene simulation. It stashes the starting lantern, latches a salt phial from the physical backpack, tests emitter position and direction after chart rotations, rides the pump cage, walks the landmarks and measured galleries on the main route through all eight districts, and reloads both an in-progress visit and a finished descent. A second trace shoots the first Bridle Hound and checks that its chamber stays cleared across a save. [Integration check](../native/check_dungeon_run.cpp)

The desktop dungeon renderer samples the shared ward ORM atlas as linear data. Roughness controls the width and strength of the highlight, while metalness tints it toward the surface colour. Eye and lamp positions determine where highlights appear on wet tissue, glazed shell and metal. The highlight follows the same lamp cone, falloff and fog as the diffuse colour, before the five-bit display conversion.

## Enemy and item surface studies

Launch the dungeon with `--shading gouraud`, `--shading wrap` or `--shading sheen`. Gouraud remains the default. The two experimental finishes use the ward atlas material IDs for bone, hide, blood, wax and scales, with a weaker response on tanned leather. The strongest net light direction comes from the same fixed and handheld sources as the base shading. Both finishes run before fog and RGB555 dithering.

| Finish | What to look for |
| --- | --- |
| Wrapped diffuse | A warm transition as light turns across flesh and bone, with a thin backlit rim. The contour approximates material thickness. |
| Damp sheen | A broad grazing highlight across rough hide and leather, with a smaller glint on smoother surfaces. The existing roughness, pigment and metallic maps control the effect. |

The Bridle Hound and Salt Purse study uses the same cooked geometry, camera and lights for each finish. Rebuild the comparison with `python3 tools/render_organic_study.py`. To inspect another cooked model, run `./build/dungeon_xr --shading wrap --preview-model assets/items/incense_cone.glb --preview cone.png`. [Surface comparison](../review/organic-shading.jpg)

For a Quest test, start the installed activity with a shading intent extra. For example, `adb shell am start -S -n org.de_xr.vesperossuary/.DungeonActivity --es shading sheen` restarts the app with damp sheen. Substitute `wrap` or `gouraud` for the other finishes.
