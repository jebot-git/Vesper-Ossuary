# The infirmary warden

The bell cage rattles above an empty collar. Scarlet piping marks the mantle, and two ward slips hang from the waist. At 2.31 m tall, the crown breaks the silhouette of a normal-sized figure. The exported floor pivot is between the boots. A single mesh and opaque vertex-colored material cover the 11 rigid-weighted bones.

| Clip | Duration at 30 Hz | Game use |
| --- | --- | --- |
| `vigil` | 90 intervals, 3.00 s | Loop while the warden watches the occupied square. Breathing lifts the coat and subtly counter-rotates the bell. |
| `procession` | 44 intervals, 1.47 s | Loop while moving the enemy between tiles. Kimodo supplies lateral hip travel and the robe counterbalances the body. |
| `knell` | 52 intervals, 1.73 s | Play once. The warning crouch occupies frames 0–26, the bell drops through frame 32 and the figure settles by frame 52. |

The controller owns tile travel. Every clip returns to its first pose without net displacement. Times above are elapsed intervals, so a 44-interval loop has 45 samples including its repeated endpoint.

## Motion generation

Two local model runs produced this pack's motion channels. The checked-in JSON feeds the build directly. A Blender rebuild only needs those files. Off-device inference, normalized 1D timing curves and named bone retargeting follow the Mecha Hack XR motion study at commit `84f4a3445c44adba213eaf38630b4878a8ec225f`. Its `art/mecha/motion-evaluation/reference` helpers provide G1 pose construction, normalization, CPU model invocation and lateral displacement measurement. The warden's rest rig, pose targets, amplitude, telegraph, timing and recovery belong to this pack.

- **MotionBricks** used the Unitree G1 FP32 ONNX graph on CPU with ONNX Runtime 1.32.0 and seed 7. The start and target each hold four poses. The target crouches to 0.63 m with raised forearms. The graph selected 12 tokens. The builder resamples its normalized shoulder and knee response across the 26-frame warning. [MotionBricks source and model graph](https://github.com/NVlabs/motionbricks/tree/54fc563aeaaf819a753d72cc9fdc6713989cdd43)
- **Kimodo** used the G1-RP-v1 model on CPU with PyTorch 2.15.0. Pose keys at frames 0, 26 and 44, seed 53, 18 DDIM steps and guidance 2 generated a 45-pose procession. The builder uses normalized lateral pelvis displacement measured relative to the ankles and applies it to hip translation and upper-body roll. [Kimodo sampler and waypoint reference](https://github.com/nv-tlabs/kimodo/tree/e1c219c99b4b94ba48be1fb6a1cbc64ecee4c954) · [G1 checkpoint, statistics and model license](https://huggingface.co/nvidia/Kimodo-G1-RP-v1/tree/3020ad8c419c244e0429d360163730c63c4ed011)

To regenerate the curves, use the two pinned upstream checkouts and Mecha Hack XR revision above. For Kimodo, stage the checkpoint configuration, statistics and weights in a directory named `Kimodo-G1-RP-v1`. Install its Python dependencies as described in the Mecha Hack XR study's `methods.md`. The driver checks the graph, weight and example hashes before running inference. Run from this repository root with the paths to those resources set in the shell.

```sh
uv run --no-project --with numpy --with onnxruntime==1.32.0 python motion/infer.py \
    "$mecha_checkout" knell "$motionbricks_graph"
PYTHONPATH="$kimodo_checkout" "$kimodo_python" motion/infer.py \
    "$mecha_checkout" procession "$kimodo_checkpoint" \
    "$kimodo_checkout/kimodo/assets/demo/examples/kimodo-g1-rp/06_root_waypoints/motion.npz"
blender -b --factory-startup --python-exit-code 1 -P tools/build_warden.py
```
