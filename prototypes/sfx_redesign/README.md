# Redesigned sound effects

The native client uses the committed WAV files and manifests in `combat_weapons`, `enemies_and_horror`, `foley_and_items`, and `environments_and_studies`. [Source credits](sources/CREDITS.json) and each bank's `cue-sources.json` record their provenance. Desktop and Quest staging copies the manifest-selected WAV files.

The original recordings, impulse responses and sound-authoring scripts are local authoring material and are not included in the repository. A clean clone can use and package the committed WAVs, but cannot independently regenerate the banks without obtaining the credited inputs and the matching authoring scripts. Historical preview reels and spectrograms are not required at runtime.
