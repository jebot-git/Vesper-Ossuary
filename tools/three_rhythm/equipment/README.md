# Vesper Ossuary equipment in Three.js

This experimental collection contains **68 textured GLBs and 182 animation clips** for the active VR inventory and its support props. Weapon and outfit selection follows the available flags in the production action and armour catalogues. Pickup selection follows the native VR inventory. Every model was rebuilt from Three.js geometry in metres. The equipment gallery lets you inspect a grip, scrub an action, wear a complete outfit, or combine individual head, body, arm and leg pieces from different workshops.

| Collection | Exports | Clips | Indexed triangles per export |
|---|---:|---:|---:|
| Melee relics | 12 | 36 | 508–844 |
| Ranged relics | 12 | 54 | 956–1,876 |
| Inventory and supplies | 20 | 20 | 136–1,150 |
| Armour pieces across 6 sets | 24 | 72 | 300–1,006 |

[Animated equipment review](../../../review/three-equipment/equipment.webp) · [Sleeve fit](../../../review/three-equipment/sleeve-fit.jpg) · [48-pixel inventory icons](../../../review/three-equipment/item-icons.png) · [Equipment manifest](../../../review/three-equipment/manifest.json)

## Open the gallery

Run these commands from the repository root or the extracted equipment ZIP.

```sh
npm ci --prefix tools/three_rhythm
python3 -m http.server 8174 --bind 127.0.0.1
```

Open [the equipment gallery](http://127.0.0.1:8174/tools/three_rhythm/equipment/). The published GLBs reference two PNGs in the adjacent `textures/` folder. Keep both folders together when importing assets into another viewer.

## Art and scale

The concept portraits establish the material treatment for representative active designs. They were cropped from the original ImageGen equipment plates. [Hourhand Rapier](../../../review/three-equipment/concepts/hourhand_rapier.jpg) · [Mercy Phial](../../../review/three-equipment/concepts/mercy_phial.jpg) · [Candle Novice](../../../review/three-equipment/concepts/candle_novice.jpg)

The roster draws on the repository’s grip profiles, contacts, attack schedules, workshop cuts, emblems and pickup briefs. The build also verifies and samples 43 archived HD color projections for the matching pieces.

Three.js builds the mesh, rigid weights and keyframed clips for each GLB. A shared 512 × 512 color atlas and linear occlusion/roughness/metalness atlas give the equipment sixteen finishes, including parchment, velvet, ceramic, steel, figured wood and leather. Oxblood cloth, teal glass, embossed brass and bone carry through from the enemy remodels.

Held relics retain the measured primary and support grips, combat sockets, action names and durations. The Grip joint stays at the tracked hand while the fittings animate. Pickups retain their support or pinch origins. The backpack's front opens toward +Z and its handle crosses the native grab point at Y = 0.177 m. The inventory includes the seven active catalogued pickups, backpack, belt purse, empty casket, all five loose round types, and the five loaded caskets. Each loaded version has six visible rounds and its own review asset ID.

The armour layers use the champion’s floor-centred, −Z-forward bind frame. Both sleeves extend from upper arm through palm, leaving the finger chains free. Each of the six available workshops supplies four independently skinned pieces that share the same atlas. The manifest carries piece masses and defences from the combat balance data. The bare hand overlay uses the existing champion skin.

## Rebuild and validate

With Node 22.15 or newer, Python, NumPy, Pillow and the repository assets available, run the following from the repository root.

```sh
npm ci --prefix tools/three_rhythm
uv run --with numpy --with pillow python tools/three_rhythm/equipment/build.py
cmake --build build --target check_pack
uv run --with numpy python tools/three_rhythm/equipment/native_handoff.py
```

The native checker requires Assimp and its dependencies on the library search path. The exporter stages and validates each batch before publishing. Use `--validate-only` to audit the current GLBs and `--zip build/three-equipment.zip` to package the gallery and assets. To regenerate the review plates and motion preview with the repository served locally, run `node tools/three_rhythm/equipment/sheets.cjs` with Playwright, Chromium and FFmpeg available.

The asset audit checks triangle and UV area, texture bindings, distinct geometry, caps, grip metadata and action identity. The fitting check verifies that a 72° unilateral elbow flex moves the matching forearm, wrist and palm. The Blender reimport check sampled the published weapon skins across 1,722 action frames, including guard contacts, moving fittings, ranged apertures and held-open poses.

The experimental native files and input fingerprints live in [native](../../../review/three-equipment/native). They are intended for integration alongside the matching rest meshes and equipment atlas. The game’s default asset selection still uses the shipping pack. Headset fit and Quest frame times require a device run.

The native equipment rest bank covers all 68 meshes. Five loaded-casket aliases are recorded separately from the empty native casket. The weapon-motion bank covers 24 relics, and the sleeve bank contains six sleeve pairs and the existing bare avatar. The native draw check emitted 156,180 indexed corners. In the browser fitting check, the upper-arm, forearm, wrist and palm transforms matched between sleeves and bare arms on both sides for all six available outfits.
