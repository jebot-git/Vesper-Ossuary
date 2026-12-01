# CC0 weapon studies

[View all 24 textured MD3s](gallery.jpg) · [Slot and grip definitions](selection.json) · [Export manifest](manifest.json) · [Artist credits and original downloads](sources.json)

Six swords, six pistols, six two-handed melee weapons and six long guns fill the Night Study equipment slots. Each export uses one complete weapon from the linked artist downloads. A spear that arrived as a shaft and blade objects retains those objects together as supplied. The source selection records the exact mesh names in each scene.

The game slot names describe the intended role. The two-handed group includes a single-blade spear, a double-ended spear, a scythe, an axe, a pilum and the Heracles striking weapon. The long-gun group includes a blunderbuss and a crank gun. Each retains its original silhouette, grip and proportions.

The native rhythm client and the browser choreography studies default to the [Infirmary Relic variant](sets/set_01_infirmary_relic/manifest.json). This variant includes animated firearm mechanisms and grip, muzzle and mechanism tags. The native client resolves each gameplay slot through that manifest and ships its referenced MD3 and TGA files on desktop and Quest. The tabletop gallery below describes the original single-pose study.

To inspect the fully open cylinder on Condemned Visage in the native renderer, run from the project root. Frame 0 shows it closed.

```sh
./build/dungeon_xr --root . --preview-model prototypes/cc0_weapon_studies/sets/set_01_infirmary_relic/models/pistol/condemned_visage.md3 --model-frame 20 --preview /tmp/condemned-visage.png
```

## Materials and fit

Painted models use the artist's albedo and UVs. The export slightly desaturates strong colours, warms the highlights and quantizes each colour channel to 32 levels. Unpainted surfaces receive a textured finish using their material colour or, for the unpainted spear, separate wood and iron colours. Skins are TGA files up to 512 pixels on the longest edge.

The origin sits at the primary hand grip. +X points along the weapon toward its tip, +Z is up, and 32 MD3 units equal one metre. All fitted dimensions come from a uniform scale. Each MD3 has a single pose. Keep the **models/** and **skins/** directories together and use this directory as the asset search root. The gallery reads those files directly and uses a common scale within each group.

## Export verification

An independent comparison recovered the same triangle set from every source and fitted MD3. The largest measured coordinate rounding error was 0.245 mm or less on each axis. A second build from the pinned downloads reproduced all 24 MD3s and 35 TGA skins byte for byte. Grip placement was reviewed in orthographic views. Headset fit remains untested.

## Rebuild

From the repository root, choose a local directory for the original downloads and run the following commands. The first command verifies the downloaded files against the artist archive hashes recorded in this package. The exporter uses Blender in background mode with automatic execution of embedded scripts disabled.

```sh
python3 prototypes/cc0_weapon_studies/fetch_sources.py /tmp/vesper-oga
blender -b -Y --factory-startup --python-exit-code 1 -P prototypes/cc0_weapon_studies/build.py -- /tmp/vesper-oga
python3 prototypes/cc0_weapon_studies/render_gallery.py
```

The gallery requires Python, NumPy and Pillow. The MD3 writer is shared with the denizen studies. The original single-pose exports remain available for study.
