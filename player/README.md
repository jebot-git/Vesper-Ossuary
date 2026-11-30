# Tracked arms and hands

The first-person body uses a 2,048-triangle bare mesh with continuous elbow, wrist and finger creases, knuckle silhouettes and nail beds built into the dorsal facets of each distal finger segment. The thumbnails face the radial side of the hand. Each arm has 28 joints, including all 26 OpenXR palm, wrist and finger landmarks. Left and right share one torso root. The mesh uses one material with dedicated skin colour and ORM atlases. The left and right forearms have distinct blue-violet vein networks, with olive undertones in the skin and finer branches toward the knuckles. Palms, fingertips and nail beds have their own texture regions. All four weighted influences fit the native skin format. [Bare arms](arms.glb) · [Bind skeleton](rig.json)

## Pose and equipment

The skeleton is in glTF and OpenXR metres, +Y up and −Z forward. Left is negative X. The authoring eye height is 1.66 m. For a seated or taller user the shoulder anchor follows the measured head height and a caller-supplied torso yaw. The elbow bends around an outward, downward pole using the Mecha Hack XR two-link method. Segment lengths come from the wearable bind skeleton. At the limits of reach the visual segments scale along their own axes to meet the measured wrist. The controller’s weapon pose continues to use the physical grip. [Mecha arm IK](../../Mecha-Hack-XR/src/arms.cpp) · [Dungeon arm solver](../native/xr_hands.hpp)

The bare mesh and equipped sleeves use the same solved pose. Resolve each GLB joint with `vesper::hands::bind` when loading. For each weighted vertex in authored bind space, `skinPoint` applies the joint's bind-to-world rotation, translation and axial scale. Multiply each result by its skin weight and add. Root placement is eye position minus the neutral eye height, rotated about world up by torso yaw. The root influences torso attachments. Upper arm, forearm, wrist and palm influences follow their own side. Suppress triangles influenced by a lost hand until that side regains a usable pose.

## OpenXR integration

1. Call `XrHandInput::appendExtensions(enabledExtensions)` before creating the OpenXR instance. It appends the available hand tracking extension and, when available, the hand tracking data-source extension. Keep a record of the extensions actually enabled.
2. Create `XrHandInput(instance, gameplayActionSet)` before attaching action sets. Call `appendTouchBindings` on the same vector as the host’s weapon and movement actions. Submit this combined vector once for `/interaction_profiles/oculus/touch_controller` with `xrSuggestInteractionProfileBindings`, then attach the gameplay action set. This preserves the host's bindings for the same profile.
3. Call `startSession(session, system, handTrackingEnabled, dataSourceEnabled)`. It creates separate grip and aim spaces per hand, checks system capability and creates the left and right default joint trackers when supported. Passing the data-source extension flag requests unobstructed hand data, leaving controller-curl synthesis to the game.
4. After each successful action sync, call `sample(side, referenceSpace, predictedDisplayTime)` for both sides. Supply the same space, timestamp and head pose to the avatar. Run the IK once per display time and share the two solved arms across both stereo views. End the session with `stopSession()` before destroying it. Destroy the input owner before its instance and action set.

Each joint tracks position and orientation validity independently. For valid rotations the retargeter maps OpenXR's −Z finger direction and +Y nail normal into each bone’s authored frame. Missing rotations can follow adjacent measured points. Missing positions inherit the posed parent and bind offset. A valid palm or wrist with three measured knuckles can supply a hand basis even if palm rotation is unavailable. Touch uses the grip origin for the handle and the measured aim orientation for the weapon and palm. Missing aim data falls back to grip orientation. Controller-generated joint estimates defer to these controller poses. With neither source, the affected side is hidden. [Khronos hand tracking and coordinate conventions](https://registry.khronos.org/OpenXR/specs/1.1/html/xrspec.html#XR_EXT_hand_tracking) · [Oculus Touch interaction profile](https://registry.khronos.org/OpenXR/specs/1.1/html/xrspec.html#semantic-paths-oculus-touch-controller-profile)

The Touch fallback uses the analog trigger for the index finger and squeeze for middle, ring and little fingers. Trigger touch distinguishes a resting index from an extended pointing finger. Thumbrest, stick and face-button touches control thumb opposition. Releasing thumb contact while squeezing extends the thumb. Releasing index touch as well produces a pointing index and raised thumb. Each side selects its own input source.

## Rebuild and check

Run the following from the repository root. The adapter compiles against the platform OpenXR headers and loader. The runtime fixture exercises the same adapter entry points, including independent per-hand tracking loss, session recreation and capacitive bindings.

```sh
python3 tools/build_skin.py
blender -b --factory-startup --python-exit-code 1 -P tools/build_hands.py
c++ -std=c++20 -O2 -I../Mecha-Hack-XR/include native/check_xr_hands.cpp native/xr_hand_input.cpp -lopenxr_loader -o /tmp/vesper-hands
/tmp/vesper-hands player/rig.json
c++ -std=c++20 -O2 -I../Mecha-Hack-XR/include native/check_xr_input.cpp native/xr_hand_input.cpp -o /tmp/vesper-input
/tmp/vesper-input player/rig.json
```

The mesh passed the atlas and triangle audit and rebuilt byte-for-byte. The offline checks exercise both 26-joint hands, controller gestures, partial data, travel beyond the default reach, loss and equipment attachment. Optical tracking quality, avatar fit and frame timing still need an OpenXR head-mounted session.
