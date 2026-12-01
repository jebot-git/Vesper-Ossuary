# PSX enemy authoring

The active roster is in `manifest.json`; district mimics and the doppelganger are authored in the separate PSX props pack.

The three CC0 3D donors are referenced relative to a local source cache. Restore the pinned original archives using `python3 prototypes/cc0_enemy_roster/fetch_sources.py --cache /path/to/cache`, then run Blender with `build_psx_enemy.py --roster prototypes/cc0_enemy_roster/roster.json --source-dir /path/to/cache` and the desired batch/output options. The source manifest records the original pages, filenames and hashes. The local cache must include any textures supplied with each original. Prebuilt runtime MD3s and TGA skins do not require the donor files.

The `cc0_weapon_studies/build.py` single-pose study exporter is retired; `cc0_weapon_studies/build_set.py` is the supported Infirmary Relic exporter.
