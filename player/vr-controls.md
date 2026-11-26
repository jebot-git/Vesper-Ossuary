# VR controls room

Run `./build/controls_xr` from the repository root with a Linux OpenXR runtime and a tracked head and hands. The desktop window mirrors one eye. Stand at a comfortable neutral height for initial calibration. STAGE supplies the floor when available. For a LOCAL-only runtime, pass the height of its origin above the floor with `--local-eye-height METRES`. To resume champion stats, equipment and world items across sessions, pass `--inventory FILE`. The file is written on normal exit. [Room preview](../review/spatial-inventory.jpg)

| Action | Physical control |
|---|---|
| Take out the backpack | Reach just behind either shoulder with an empty hand, squeeze the grip, and bring the handle forward. The sack hangs upright with its opening facing you. Release to leave it suspended. Carry the handle back over either shoulder to reseat it, even with the grip still held. |
| Move an item | Hold the grip on its model. Release inside a bag pocket, on a compatible doll socket, or into open space to drop it. Reach to the grounded model and hold the grip to pick it up. |
| Quick stash | Carry the item or latched weapon back over either shoulder. Crossing into the shoulder area stashes it even while the grip stays squeezed. A full pack signals red at the hand and leaves the item with you. |
| Equip armour or weapons | Drop armour onto the doll’s head, chest, arms or legs. Drop weapons onto its left or right brass belt socket. An occupied compatible destination gives the displaced piece back to your hand. Grab a worn piece on the doll to take it off. |
| Draw and reholster | Squeeze the grip at a hip to latch that weapon. A fresh squeeze at either hip reholsters or exchanges it. One-handed pairs work independently. A long weapon droops in one hand. Squeeze and hold its visible foregrip with the empty hand to brace it; reaching near the foregrip alone leaves it unstable. |
| Fight | With the pack stowed, a fresh trigger pull fires a ranged weapon along its posed muzzle. Swing a melee weapon through the target. Mass and reach affect lag, sag and rebound. The visible bending shaft also moves the strike surface and muzzle. Follow the signed mark when the practice Warden’s guard breaks. Its guard and health reset after defeat. |
| Use an item | Press the trigger while holding it, including while the sack is open. A Mercy Phial or salt ration is prepared first. Bring it to the mouth after activation to consume exactly one. A suture spool binds a wound, the register shows vitals, the coin rings, and the key or pass highlights the ward exit. |
| Move | Physically walk, turn, lower into a crouch or prone posture, or jump. A two-metre walk charges stamina using carried load. Natural head movement supplies the view. |
| Climb | Hold the grip with an empty hand on a brass wall grip. Pull down and alternate hands to ascend. Release both to land on the ledge or fall to the floor. |
| Pause and resume | Press the left Touch menu button. Tracking continues in the pause view. Release the grip and trigger before initiating a new interaction after resume or tracking loss. |

Optical hands use a thumb–middle pinch for grabbing and a thumb–index pinch for firing or switching a lamp. Controllers use squeeze for grabbing and the index trigger for using the held item. Each action requires a fresh press after tracking resumes. The controller grip position anchors the palm and weapon handle. The pointing pose supplies their forward direction.

The trail sack has a patched canvas lining, a reinforced leather base, two gusseted side pouches, and a wool bedroll lashed above the handle. Each usable storage cell has a stitched leather keeper. The front is open for loading, and rotating the carry handle reveals the exterior and harness. [Trail sack exterior and interior](../review/trail-sack.jpg) · [Runtime model](trail-sack.glb)

The starter champion has nine storage cells. The count is four plus effective Strength divided by ten, Dexterity divided by 25, and pocket bonuses on worn pieces, using integer division and a four-to-24-cell limit. The Rook Courier body piece in the starter bag adds three pockets. Lower capacity leaves occupied overflow cells visible for removal. Hip and hand weapons, worn armour, and the contents of the pack each count once toward load. [Inventory ownership and capacity](../native/vr_inventory.hpp)

For a headset-free image, run `SDL_VIDEODRIVER=offscreen ./build/controls_xr --preview /tmp/vesper-inventory.png`. The preview feeds simulated controller poses through the shoulder draw. The controls room is a practice space with a passive target and climbable ledge. Standalone Quest packaging, on-device performance and physical comfort testing remain pending.
