# Original enemy surface projections

The 67 `.npy` files contain linear RGB byte triples in the original enemy GLBs' POSITION accessor order, including all 16 retired actors. They are donor-derived color refinements for the original geometry, not replacement meshes. `manifest.json` records the canonical target, fitted Tripo donor and donor SHA-256, payload SHA-256, geometry-layout fingerprint, and projection coverage. The saved `target_sha256` is the whole-file hash before materialization; materialization changes that hash while preserving the layout fingerprint.

The projection first searches the nearest donor triangle, rejects distant and opposing surfaces, interpolates its UV, converts its sampled sRGB base color to linear, and applies a distance-weighted blend after accounting for the original shared ward atlas. For models with less than 10% direct correspondence, a bounded normalized-body-space donor palette pass adds variation on eligible original materials. This fallback is not a claim that donor anatomy or texture features align exactly. Wet-eye, tissue, membrane, blood/glass and eye-named joint regions are protected to preserve gameplay readability.

The current batch samples 33,662 direct vertices and 43,735 fallback vertices; 70,137 of 223,602 total source vertices change after byte quantization. The count includes the 67 original enemies and the latest four locally remodeled assets. `tools/original_surface.py` materializes these arrays into the original GLBs, preserving original color data in `_VESPER_BASE_COLOR`; the native cooker uses the preserved original colors for surface classification. Mesh positions, UVs, triangle order, joints, weights and authored clips are not changed by the color postprocessor.

To regenerate after a source geometry change:

```sh
blender -b --factory-startup -t 2 --python-exit-code 1 -P tools/project_denizen_surface.py
python3 tools/original_surface.py denizens
```

The applicator validates each target layout and payload hash. Run the native cook pipeline after applying it. To reproject a single model, append its slug after `--` on the Blender command line. `review/denizen-surface-proof/` contains same-geometry Cycles color proofs for active Mirrorgraft and retired Triptych Lynx. `review/original-art/` contains original-rig Hound and retired Moth gait/attack before-and-after videos. These examples show subtle color changes; full runtime appearance and damage behavior require independent checks.
