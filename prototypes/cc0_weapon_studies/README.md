# Infirmary Relic weapons

The native rhythm client uses the [Infirmary Relic manifest](sets/set_01_infirmary_relic/manifest.json) and its 24 MD3 weapons and TGA skins. Six swords, six pistols, six two-handed melee weapons and six long guns retain their gameplay slot IDs. Pistols and rifles include authored mechanism clips and interaction tags.

The models derive from complete CC0 artist weapons; source pages and pinned download hashes are recorded in [sources.json](sources.json), and fitting instructions are in [the active recipe](recipes/set_01_infirmary_relic.json). The primary hand grip is the origin; MD3 +X points toward the tip, +Z is up, and 32 MD3 units equal one metre.

To rebuild, obtain the source archives in a local cache, then run Blender with the active recipe:

```sh
python3 prototypes/cc0_weapon_studies/fetch_sources.py /tmp/vesper-oga
blender -b -Y --factory-startup --python-exit-code 1 -P prototypes/cc0_weapon_studies/build_set.py -- /tmp/vesper-oga --recipe prototypes/cc0_weapon_studies/recipes/set_01_infirmary_relic.json --out prototypes/cc0_weapon_studies/sets/set_01_infirmary_relic
```

The downloads are external and Blender and NumPy are required. The fitted assets ship with the game; rebuilding is not needed to run it. Grip and sightline fit should be checked in the headset after changing a model.
