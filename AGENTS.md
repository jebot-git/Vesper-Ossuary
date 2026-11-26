# Working on Vesper Ossuary

This repository owns the art and sound of a first-person, square-by-square dungeon crawler. Start with README.md for the pack, props.md for grips and sockets, motion/ for the warden's source curves, and audio/README.md for cues. The example encounter uses a two-metre grid. The same exports must work at natural scale on a PC and on standalone Quest.

## Engine ownership

The production game uses a custom C++ engine based on Mecha Hack XR for desktop and standalone Quest OpenXR. Keep scene data, input actions, simulation and motion timing usable from C++. Godot is confined to the initial prototype under tools/import_check. Keep production builds and exports independent of Godot imports, scenes and scripts.

Use native/check_pack.cpp for the desktop handoff. It exercises Mecha Hack XR’s WorldMesh vertex representation and animation coordinate conversion. The existing Mecha original_assets.cpp loader reads face-colored JSON and has game-specific budget tables. It needs an adapter to load the dungeon GLBs. Preserve published GLBs as portable input and put any future offline native cooker beside the C++ integration. Keep Assimp in offline tooling unless the engine explicitly adopts it.

## Take an asset through production

1. Inspect the nearest existing asset, its generator and its row in review/catalog.json. Record the new asset's play function, expected viewing distance, size, pivot, facing, silhouette, color accent and triangle cap before modeling. For an encounter, specify which square holds the viewer, threat and pickup.
2. Use the Blender director skill to choose modeling, motion, optimization and export work. Independent contributors can own disjoint assets. Keep catalog updates and integration with a single owner. Work in a fresh background Blender for repeatable export. Use Blender MCP to inspect a live workspace or review an isolated scene. Preserve the artist's current file.
3. Block out in metres. Model a weapon about its grip, a pickup about its support point and a doorway about the threshold center. Author one distinguishing negative space or contour per object. Oxblood cloth, tarnished brass, chalky bone and desaturated teal carry the infirmary theme. Build original silhouettes. At grid distance, a player should recognize the bell opening, fork tines, arch clearance and key bow.
4. Place editable procedures under tools/, source inputs under reference/ or motion/, and finished GLBs under assets/. Use stable descriptive filenames. Rebuild a single changed asset group, inspect the export, then rebuild affected presentation images. Keep credentials, provider download links with signed queries and local model caches outside Git.
5. Verify the exported GLB with tools/audit.py and the C++ handoff check in README.md. Render review/encounter.jpg for scale or occlusion changes. Check the item icon at actual slot size. For new assets register their caps and include them in the review. Update catalog hashes with --record after reviewing intentional changes. Run the auditor again without flags. Summarize changed outputs, measured costs, provider provenance, validations and any hardware evidence.

## Mesh and motion contract

- The authoring ceiling requested for Tripo is 5,000 quads per model. Choose P series explicitly. Use P2 with quad output for editable cages. Ask for the smaller role budget wherever possible. Preserve the raw source, dry-run payload, task record and actual credit charge. Verify quad, triangle and other polygon counts from the returned source because the requested face limit alone does not describe topology. Convert and color locally, then measure indexed triangles in the GLB.
- Runtime caps in tools/audit.py apply per asset. The current warden gets 3,000 triangles, handheld objects 500 each, modular fittings 800 each and the offering font 1,800. Favor a single opaque vertex-colored surface. The existing pack needs zero texture reads for base color. Account for visible instances, skinning, fill and shadow passes separately in a scene budget.
- Apply a material that multiplies the vertex palette into base color. Preview under both cool fill and candlelight. Keep fine identifying features on the front or silhouette. Build repeated fittings as instances in the consuming level.
- Follow the Mecha Hack XR motion workflow. Measure or generate Kimodo gait and MotionBricks transition curves offline. Keep model revision, source hash, samples, retargeting and clip semantics with the motion. Check foot contact, loop endpoints, attack anticipation and recovery on the actual warden. Export baked clips and a grounded root. Let the game own grid translation. Never move the tracked head from an enemy clip.
- Keep visual geometry separate from game collision. Use two jamb colliders for a passage, a capsule for a walking enemy, and simple pickup volumes. When integrating, verify a whole grid step through the arch, wrist alignment on both hands and stable tracking during turns. Record headset/runtime, refresh rate, renderer, visible instance counts and CPU/GPU frame times in a real-device test. Keep offline budget results distinct from headset performance results.

## Service workflow

Use archived inputs for ordinary rebuilds. For a new paid generation, use the Tripo skill's dry run to communicate the model, parameters, output and cost and apply the service confirmation rules. Keep the task ID and resume it on a timeout. For Suno use a named cue, prompt and idempotency key. Audition completed takes, confirm credit-bearing downloads when the tool requires it, and save mono assets for positioned sounds. Record the take IDs, audio conversion, duration and intended trigger. Keep each source retrievable or preserve a local master.

If a provider is unavailable, complete independent assets, preserve the specific failure and label any authored substitute. A generated prompt, plan, preview or historical curve alone cannot substantiate a claim of new inference.

## Workspace integration

Carry forward the parent de-xr conventions for any future runtime or tools with UI. Keep spatial scale, stereo and native Wayland support intact. Use FLTK by default for new desktop interfaces and bitmap UI text. Build optimized local installations as the regular user. The current pack can be rebuilt and inspected without installation.
