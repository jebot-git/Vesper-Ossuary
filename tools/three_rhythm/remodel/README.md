# Vesper Ossuary · Three.js roster

This pack contains the 34 non-retired library enemies and the Mimic and Doppelganger encounter specials. The exporter reads the native retirement list used by the desktop and Quest game. Each GLB contains one indexed textured skin with an articulated skeleton and eleven clips. The encounter uses metres, with +Y up, +Z facing the player and a floor-centred origin. The 34 library figures use their catalogued heights and floor clearances. The two specials were authored at 0.80 m and 1.78 m respectively.

[Common-scale lineup](../../../review/three-roster/lineup.jpg) · [Animated attack comparison](../../../review/three-roster/attacks.webp) · [Export manifest](../../../review/three-roster/manifest.json)

## Inspect a resident

From the repository root, run the following commands.

```sh
npm ci --prefix tools/three_rhythm
python3 -m http.server 8174 --bind 127.0.0.1
```

Open [the roster viewer](http://127.0.0.1:8174/tools/three_rhythm/remodel/). Select a resident and its motion, then orbit the figure or scrub its attack. The concept link opens an individual reference image for the selected character. The packaged GLBs each reference two PNGs in the adjacent `textures/` directory.

## Art direction and construction

At a viewing distance of one dungeon square (two metres), the principal reads are the identity of the attacker, its raised implement and its exposed target. The active concept references establish gilt outlines against oxblood cloth, articulated chalk-bone struts, teal glass and a warm aperture. Each manifest record points to its own cropped reference image.

The original fitted HD donor directory cited by the historical manifest was unavailable. The new ImageGen plates interpret the original encounter briefs and surviving designs. For each library enemy the build verifies the archived HD projection's SHA-256, samples the nearest projected tones per surface finish, and uses them to tint the newly painted atlas. The manifest carries the historical donor fingerprint. The two specials use the new plate palette directly.

All geometry is created in Three.js. Custom section lofts, garment panels, shell valves, lamps, tools and joint housings are assembled as a single skin per character. Rigid joint weights preserve the mesh representation used by the C++ handoff. The material generator paints a shared 512 × 512 sRGB color atlas with gilt embroidery, bone seams, hammered and oxidized metals, glass striations and hide grain. A second, linear atlas carries occlusion, roughness and metalness. The runtime triangle cap is 5,000 per enemy and 3,000 for the original Warden.

Three.js authors the joint tracks and exports the GLBs. Attack anticipation follows the archived brace envelope, followed by contact on frames 28–32 and recovery to rest on frame 48. Idle, locomotion, warning, evasion, counter, stagger and four wounded takes accompany the attack. The gait incorporates the archived Kimodo sway curve. Artist-selected combat joints and newly fitted surface sockets travel with the model. The game owns movement between squares.

## Rebuild and verify

Use Node 22.15 or later and Python with NumPy and Pillow. From the repository root, run the following commands.

```sh
npm ci --prefix tools/three_rhythm
cmake --build build --target check_pack
uv run --with numpy --with pillow python tools/three_rhythm/remodel/build.py --native build/check_pack
```

The C++ check requires the Assimp runtime and its transitive shared libraries on the library search path. Use `--validate-only` to check the existing export. The Python audit checks triangle and UV area, atlas boundaries, texture references, draw surfaces, unique geometry, caps and the library actors' combat joints and clip durations. The C++ check imports every GLB, samples each animation on its weighted vertices, checks loop seams, and assembles the production WorldMesh representation. These are offline checks. Real-device stereo timing and headset readability require a headset run.

To regenerate the gallery, serve the repository as above, make Playwright and its Chromium browser available to Node, then run the following commands.

```sh
node tools/three_rhythm/remodel/sheets.cjs
node tools/three_rhythm/remodel/motion_preview.cjs
```

After rendering the gallery, run `uv run --with numpy --with pillow python tools/three_rhythm/remodel/build.py --validate-only --zip build/three-roster.zip` to package the active GLBs, shared textures, manifest, individual reference images and gallery. Preserve the sibling `models/` and `textures/` paths when extracting individual assets.

## Native motion and anatomy

Run `uv run --with numpy python tools/three_rhythm/remodel/native_handoff.py` to cook the experimental VDM4 motion archive and per-triangle anatomy bindings under `build/three-roster-native/`. The cooker accepts a fresh directory through `--output`. Its nine native takes per resident cover locomotion, offensive response and injury. The GLBs retain all eleven authored clips. These archives use the remodeled skins' bone indices and triangle order and must be paired with the corresponding rest meshes.

The 36 actors have 76,203 triangles combined (572–4,006 per model) and 396 GLB clips. The native archive contains 324 takes in 7,321,187 bytes. Anatomy bindings identify 45 detachable triangle ranges. Desktop C++ playback exercised 360 living, detached and corpse poses with a peak of 4,539 triangles including injury geometry. Rebuilding the GLBs, textures and manifest from a fresh output directory reproduced them byte for byte.
