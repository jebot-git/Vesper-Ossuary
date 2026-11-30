# Three.js rhythm animation study

The Bridle Hound opens its jaw late in the wind-up. The Ink Surgeon turns its chest and draws back its striking arm earlier. Both gestures resolve into the shipped contact poses on frames 28–32 of the 30 fps attack. The meshes, materials, bone hierarchy and beatmap come from the production pack.

## Inspect the two clips

From the repository root, run the following commands with Node, npm and uv installed. The export step needs a fresh output directory and runs once.

```sh
npm ci --prefix tools/three_rhythm
uv run --with numpy --with pillow python tools/three_rhythm/study.py --assets-only
python3 -m http.server 8174 --bind 127.0.0.1
```

Open [the local viewer](http://127.0.0.1:8174/tools/three_rhythm/). Select an enemy and scrub the same frame on both rigs. **Go to contact** aligns both views to the first active frame. The viewer reads the edited GLBs from `build/three-rhythm`.

## Compare in the encounter

The [eight-second comparison](../../review/three-rhythm-comparison.mp4) shows the same native replay three times. The left panel uses current gameplay. The middle panel lets the flankers finish their existing recovery and uses distance travelled for gait. The right panel adds the two Three.js edits to that same playback. Compare the middle and right panels to isolate the authored changes.

To reproduce the video with FFmpeg installed and the native build configured, run the following from the repository root.

```sh
cmake --build build --target dungeon_xr
uv run --with numpy --with pillow python tools/three_rhythm/study.py
```

The authoring script composes local quaternion tracks, writes them into temporary GLBs and runs the production motion cooker. It verifies the weapon socket at every active frame. The renderer checks that camera and music transport traces match across all three takes. This study measures animation changes on existing meshes. Modeling quality and Quest frame times need separate comparisons.

The [wind-up stills](../../review/three-rhythm-poses.jpg) show a lower head position on the hound and the surgeon turning the blade across its body. Measured against the original, peak weapon socket displacement during anticipation was 20.3 cm for the hound and 34.3 cm for the surgeon. Both active windows matched within 0.001 mm. The two recovery-enabled native takes differed in 77 of 160 uncompressed frames. The close moving camera frequently obscures the flankers, so the isolated views are easier to judge.
