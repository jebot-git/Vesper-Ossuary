# Enemy combat effects

Each image is an original four-frame flipbook on a 64 px grid. The shared color atlas uses straight-alpha sRGB RGBA. The single-channel emission texture is linear. Sample it with the same frame coordinates and multiply by the displayed RGB and preset emission gain to light the painted highlights. Dust stays matte. The catchable projectile has a hollow mint quatrefoil, the dodge-only projectile has three hooked oxblood thorns, and the returned projectile has a split golden quillon below its ivory spearhead. These silhouettes carry the distinction in grayscale. [Frame review](../review/combat-effects.png) · [Half-speed particle preview](../review/combat-particles.gif)

## Native rendering

Use the frame rectangles and center pivot in the manifest. Rectangles are in pixels from the upper-left. Normalize by the atlas dimensions and orient the quad’s top edge to the first PNG row, following the negative local-Y scale in the Mecha renderer. Each frame has at least four transparent texels around the visible ink. Magnify with nearest filtering. Limit minification to mip level 2 to keep adjacent cells out of the filter footprint. A half-texel inset at each frame edge also keeps bilinear taps inside the selected cell. Both textures together occupy 1.25 MiB before mipmaps when uploaded as RGBA8 and R8. [Combat manifest](combat.json) · [Mecha billboard implementation](../../Mecha-Hack-XR/src/render.cpp)

In the native scene, the guard bar carries lancet finials and two converging ivory lozenges. Three amber lancets mark the emitter of an imminent volley. The exposed ranged weak point carries a split almond-shaped frame around its aim aperture. Both eyes project the same world-space guide.

Advance the sprite age once per shared world tick. Select frame `floor(ageSeconds * fps)` modulo four for loops or clamped to three for one-shots. Expire transient instances at their preset lifetime. For a telegraph or exposed counter target, keep the cue attached to its posed joint until its gameplay window closes. For a bolt, move the same world-space centre used by its collider and despawn it on interception, impact, or expiry. The native projectile pass samples the straight alpha as a hard cutout. Visible texels write depth so overlapping volleys and walls occlude correctly, while a catch ring’s empty centre stays open. Derive their orientation from the shared head centre for stereo. [Mecha effects audit](../../Mecha-Hack-XR/docs/EFFECTS.md)

| Orientation | Placement |
|---|---|
| `camera` | Face the shared head centre and preserve world up. |
| `camera_upright` | Keep the quad vertical at the floor contact and yaw toward the shared head centre. |
| `guard_line` | Face the viewer and rotate the drawn line along the authored defensive direction. The art's long axis runs six degrees above horizontal. |
| `dodge_direction` | Rotate the up-pointing chevrons toward the indicated safe movement. |
| `velocity` | Project travel onto the view plane and align the sprite’s long axis to it. Keep the previous orientation when velocity points directly along the sightline. |
| `swing_plane` | Place the arc on the weapon’s attack plane and orient its leading edge to the sweep. |

Emit secondary particles once when their preset is triggered. Use the prescribed cone half-angle to spread them around the event direction at the given speed. Apply gravity along world down. A chip or cinder expires at its own lifetime. Cap the shared pool at 32 projectile quads, 16 attached cues and 32 transients, including secondary particles. Keep a slot for every live attack projectile and tell by applying the encounter limits before spawning the volley. Drop excess cosmetic chips and dust first. The bounded particle counts and separate update/draw stages follow the native Mecha effects approach. [Particle and sprite values](combat.json)

The native dungeon and practice room use PSX-style RGB555 output with a 4 × 4 ordered dither, nearest-texel magnification and nearest mip selection. Dungeon lights and fog act on the surface before colour quantization. The projectile emission mask picks out painted highlights in dark corridors.

## Attack feedback

| Event | Effect and placement |
|---|---|
| Directional block, dodge or ranged warning | Place the guard bar, three chevrons or three-pronged fan near the attacking joint during anticipation. The open shapes preserve a view of the moving weapon. |
| Weapon release and melee sweep | Trigger the short socket flash as the weapon commits. Follow the swing plane with the painted arc. Emit interception sparks only after the collision event. |
| Enemy dodge or tackle | Leave a short wake behind the moving body or lift a low pair of dust puffs from the contact point. |
| Stagger and counter | The wax seal splits as guard breaks. Four mint corners open around the weak point during the actual recovery window. |
| Successful return | Spawn the lozenge at the tracked return socket. Emit the ivory impact and four cinders at the struck weak point. |

The projectile billboards are 0.41–0.48 m across including their transparent margins. At two metres, the visible art spans roughly seven to ten degrees, depending on its animation frame. Their physical shapes and continuous travel remain visible between the short release and impact effects. The full budget is 80 quads or 160 triangles before stereo drawing. These are authored limits. Headset fill rate, stereo readability, comfort and exposure still require real-device review.
