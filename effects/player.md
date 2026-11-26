# Tracked player weapon effects

Player effects sit at the authored guard, striking face, catch disk or return socket in grip-local metres. Transform the attachment with the tracked weapon pose for that simulation sample. For a confirmed hit, keep the burst at the sampled world contact as the hand follows through. The 0.11–0.32 m quads carry short marks around the surface, leaving the hand and the target visible between them. [Player presets](player.json) · [Animated scale review](../review/player-effects.gif)

| Event | Feedback |
|---|---|
| Edge or point stroke | Follow the tracked stroke with the split gold ribbon or paired ivory scratches. Orient the ribbon in the measured swing plane. Aim the scratches along projected tip velocity. |
| Blunt strike | Compress the horizontal shock line against the impact and release three foil flecks into the contact hemisphere. |
| Matched directional guard | Align the two fans of sparks with the weapon’s guard segment at the actual contact. The art’s long axis is horizontal. |
| Directional guard-break mark | Attach the split-shaft arrow to the exposed weak point. It points right (+X) in the unrotated image. Rotate it in the shared centre-eye view plane so the tip follows the signed stroke direction. |
| Inward guard-break mark | Keep the nested doorframes facing the shared head centre during a thrust into depth. Both mark quads are 0.32 m wide around the authored 0.20 m weak-point diameter. Loop the selected mark until it is accepted, interrupted or timed out. Its central 10 × 10 pixels stay transparent in every frame. |
| Counterstroke | Place the gold quillon marks on the accepted stroke through the enemy opening. |
| Ranged weapon release | Pistols and rifles release six brass petals. Crossbows show paired springing traces. Occult relics open four stained-glass leaves. Keep the centre of the return socket clear. |
| Standard shot | Move the winged gold-and-ivory head with the world projectile. Align its long axis to projected velocity. Its width is 0.24 m including its transparent surround. |
| Interception and aimed return | Fold the three broken mint arcs into the catch aperture on a successful interception. Use the existing ivory lozenge for the returned bolt and the existing impact at an exposed weak point. [Returned bolt and impact](combat.json) |
| Rearm | Attach the small three-tooth escapement to the weapon at its rearm event. Play once per accepted cycle. |

The atlas has 56 individually painted 64 × 64 frames on a 512 × 448 texture. The matching R8 mask selects mint, ivory and gilt highlights. Color and mask occupy 1.09 MiB together before mipmaps at RGBA8 and R8 respectively. Follow the enemy atlas sampling, blending and stereo conventions. The two manifests share the same scene limits of 32 projectile quads, 16 cues and 32 transients. Both hands draw from that pool. A stroke emits a single accent when its action or contact event is accepted. Foil bursts have two or three particles and last 0.18 seconds. [Native renderer handoff](README.md)

Run `python3 tools/build_player_effects.py` from the repository root to rebuild the atlases, manifest and preview. The generator checks each frame’s visible margins, alpha coverage, emissive coverage and distinct artwork. The preview plays the actual presets and particle trajectories at half speed with a common metres-to-pixels scale. PC OpenXR and standalone Quest readability remain unmeasured.
