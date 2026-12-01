# Tracked armour in the native rhythm dungeon

The six armour sets use the standalone MD3s and their TGA skins for pickups, held pieces and the equipment doll. The doll restores the wear height recorded in each piece's manifest. The same ground bounds drive drawing and pickup.

First-person sleeves use the bind pose in `player/rig.json`. The cooker matches each published triangle group to its source Blender part, with a one-millimetre positional tolerance. It fits the upper and lower sleeves between the champion's shoulder, elbow and wrist. The rigid hand plates bind to the palm and leave the finger chains free. Both optical tracking and Touch controller poses use the same fitting. Armour wear and injury use the existing avatar simulation.

To rebuild the fitted archive and mirror part index from the repository root, run

```sh
blender -b --factory-startup --python-exit-code 1 -P tools/cook_psx_wearables.py
```

The mirror actor draws the animated face, torso and legs from the authored doppelganger. Its visible head, body and leg armour come from the corresponding animated set surfaces for the player's actual equipment. Its hands, sleeves and held weapons reflect the currently tracked pose. This supports mixed sets and empty equipment slots. The generated index and fitted archive ship under `player/`.

After regenerating the active models, refresh their manifest from the repository root with `python3 prototypes/psx_props_armour/refresh_manifest.py`. The manifest is the active roster; retired studies are not rebuilt.
