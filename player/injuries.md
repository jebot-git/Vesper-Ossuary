# The champion's last grasp

The bare arms and every arm layer use the same injury selection in bind space. A blow that wounds the arms can split the sleeve at high health. Severe systemic injury spreads across both forearms. Mending a local arm wound and restoring health can close a surviving champion's skin. The champion's existing health and body-part wound fields determine the appearance after a checkpoint reload.

| Condition | Visible change |
|---|---|
| Above 80% health | The living skin atlas shows its usual veins and pallor. |
| 80% health or less, or a torso wound | The right forearm and hand darken. Equipped fabric and metal take a stain over the same area. |
| 50% or less, or an arm wound | The right sleeve and skin open along the forearm. Five cords of muscle run beneath a curling lip, alongside a pale tendon and a fluid strand. |
| 25% or less | The left forearm splits. Bone shows through the right arm. The back of the right hand opens, two outside digits lose their ends, and thin fluid threads hang vertically as the wrists turn. |
| Death | The right hand and distal sleeve separate as a single captured pose. The cut forearm stays tracked. The hand tumbles, lands at the dungeon floor and leaves a growing pool. Looking down reveals the remains. |

This design borrows the separation of convincing motion from expected anatomy in *The Thing*, readable loss of extremities from *Dead Space*, constricted posture from *Silent Hill*, and the newly visible threat after a rupture in *Biohazard 4*. The Vesper champion's forearm opens like a split seam before the hand falls, preserving a recognisable wrist and glove throughout.

The overlay samples four purpose-painted strips in the original 512 px skin atlas. Physical trajectories and gravity use the room's world space. Across the 32 equipped sleeves, the largest combined pose in the four tested injury stages contained 3,232 triangles. The highest net increase over its healthy sleeve and arms was 90 triangles at the sampled pose. The injury clock advances only with simulation time. A tracking reset or room-space reset discards detached poses. Reloading a dead champion can establish a new fallen hand from the first valid tracking sample.

Run `python3 tools/render_champion_wounds.py` after building the native fitting room to regenerate the comparison. Each panel uses the same arm renderer as the headset. [Native views at five health levels](../review/champion-wounds.jpg)
