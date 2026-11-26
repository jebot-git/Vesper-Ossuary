# Tracked weapon refinement

The Court Seal tests a directional guard and counterstroke. The Rose Window tests interception followed by an aimed return. Both fit one tracked hand. Socket coordinates below are in metres in the exported GLB, relative to the grip at (0, 0, 0). Local +X runs across the hand, +Y points up and −Z points down the dungeon lane. The GLB carries these anchors in `meshes[0].extras.vesperCombat`. Transform them by the tracked hand pose at each simulation sample.

## Court Seal

The teal stones at the ends of two brass wings frame a straight steel guard. Negative space under each wing separates the guard from the iron stem. Above it, the widening iron and brass head ends in an oxblood die with a pale inlaid eye. The die supplies a second point that the player can track through a counterstroke.

| Contact | Local geometry | Use |
|---|---|---|
| Guard | Segment from (−0.173, 0.159, −0.115) to (+0.173, 0.159, −0.115) | Match the steel band's midpoint and orientation to the directional tell during its defense window. Place block feedback at the nearest point on the segment. |
| Strike | Cap centre (0, 0.382, −0.277), normal (0, 0.809, −0.588) | Sweep the seal face between hand poses during the opening. The red die has a 0.093 m outer radius. Use the swept contact to judge the requested strike direction. |

The measurements include the generator's 36° grip pitch. The wrapped handle and guard have bilateral clearance. A left-hand player can present either wing without changing the contact definition.

## Rose Window

Six blood-red and teal glass leaves define the interception plane. The brass inner rim frames a clear aperture. Two vaulted ribs suspend a smaller ivory ring farther along the aim axis. As the player moves the wrist off-axis the rings separate in the sight picture. Aligning them around a weak point gives a return direction while the target stays visible.

| Contact | Local geometry | Use |
|---|---|---|
| Catch | Disk centred at (0, 0.290, −0.036), normal (0, 0, −1), gameplay radius 0.123 m | Intersect the marked incoming projectile's path with the moving disk. The outer stone decoration extends beyond this radius. Cue the capture at the point of crossing. |
| Return | Socket (0, 0.290, −0.170), direction (0, 0, −1) | Send the riposte through the ivory ring, along the line joining the near and far centres. The two sights are 0.134 m apart. |

Both sockets lie on the centreline. Gripping the relic in either hand preserves the same firing axis. The two rings and target should remain readable while aiming through one square of incoming projectiles.

## Evidence

The two isolated exports passed the repository GLB audit, including atlas bindings, nonzero triangle and UV areas, and cell gutters. Court Seal uses 552 triangles and Rose Window uses 1,460, each in one mesh primitive. Mirrored camera views of the imported exports confirm that both guard ends and both sight rims read from either hand. The socket geometry is ready for native prototype testing of guard timing, interception and riposte in a headset.

The refinement sheet shows a grip-side view and an aimed view of the exported shapes. The Rose Window's second view looks nearly down its return socket.
