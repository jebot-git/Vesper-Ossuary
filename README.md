# Vesper Ossuary

An original gothic infirmary for a first-person, grid-based dungeon crawler. The production game uses the Mecha Hack XR / Iron Soldier XR C++ graphics and sound engine, with desktop and standalone Quest OpenXR in mind. Godot is an optional initial prototype tool.

## Current game assets

The rhythm client uses the [PSX district roster](prototypes/cc0_enemy_roster_psx/manifest.json), [district chests and modular armour](prototypes/psx_props_armour/manifest.json), and [backpack and pickups](prototypes/psx_backpack_pickups/manifest.json). The [Infirmary Relic weapon pack](prototypes/cc0_weapon_studies/README.md) contains its 24 fitted weapons and source credits.

## Rhythm combat prototype

The native rhythm prototype equips the 24 weapons from the CC0 Infirmary Relic set. It loads the original MD3s and their TGA skins at runtime. Pistols use the authored cylinder, hammer and trigger animations, and rifles use the lever and bolt animations. [Weapon manifest](prototypes/cc0_weapon_studies/sets/set_01_infirmary_relic/manifest.json)

The native dungeon client plays four Vesper soundtrack sets in Intro → Advancing → Combat order. Approach a group to enter beat-timed combat. The score moves you between opponents while your tracked hands aim, guard, strike or cast. Defeat the group or retreat to return to tracked walking. [Track list, beatmaps and controls](audio/rhythm/README.md)

The illustrated field manual explains how to read inscriptions, treat wounds, use supplies and handle weapons. It includes the full weapon and armour tables. In the headset, open the sack to read the parchment map and inspect the wound marks on the equipment doll. [Download the field manual (PDF)](player/field-manual.pdf)

The [game design rules](DESIGN.md) define directional VR melee, ranged weak-point ripostes, enemy references and texture-led art direction.

The PSX roster provides 32 district denizens and two roamers; dedicated district mimics and a doppelganger use the props pack.

![Approaching the bell-headed warden](review/encounter.jpg)

## Native release packages

Build from the repository root on the Linux development machine. The scripts write the packages to `build/releases/`.

| Target | Build command | Launch |
| --- | --- | --- |
| Linux x86-64 | `tools/build_linux.sh` | Extract the tarball and run `./vesper-ossuary`. |
| Windows x86-64 | `python3 packaging/windows/package.py` | Extract the ZIP and run `Vesper Ossuary.cmd`. |
| Standalone Quest 3 | `python3 tools/build_quest.py` | Sideload the APK and open Vesper Ossuary from Unknown Sources. |

The desktop clients use the active OpenXR runtime. The Linux packaging script uses Fedora/Nobara RPM metadata. Cross-builds reuse the sibling Mecha Hack XR target builds and the Iron Soldier XR dependency cache. Windows also uses libpng from the sibling fltk-vr tree. Quest uses Android SDK platform 34, build-tools 36.1.0, NDK 29.0.14206865, and a JDK. The default sideload build uses the local Android debug keystore.

Explore the [Nocte rhythm prototypes](prototypes/nocte_rhythm_combat/README.md) for the retained interactive combat studies.

Playable builds use the standard models. The HD equipment and denizen authoring studies are kept in a separate local archive.

## First dungeon stage

Run `./build/dungeon_xr` from the repository root for a seeded descent of at least 150 physical metres per floor. Each of the eight Gothic and Victorian districts has ten main-route landmarks, two side loops and measured gallery wings. The gallery wings fold into quarter-turn cloisters or continuous rotundas according to the tracked floor. Open rotunda bays frame the surrounding district. Backwards-driven rollers and sideways ferries cross halls larger than the tracked floor. Side passages add low lintels, jump sills and grip-driven ladders between landings. Handheld lights change what you see and how each resident responds. [Launch and play](dungeon/README.md) · [District gallery](review/dungeon-districts.jpg) · [Light comparison](review/dungeon-lighting.jpg)

Each floor mixes eight animated district species across patrols, side passages and landmarks. Paired residents take turns telegraphing attacks. Chests give supplies and sometimes equipment; some awaken as mimics and fight before releasing their rewards. Generated rewards hover and glint until collected, while items you drop yourself fall normally. Residents can attack and kill the champion. Their changing gait, exposed organic weapons and detached parts track actual damage. The full roster carries the new motion clips. [Injury and transformation](combat/physiology.md)

## VR controls

Run `./build/controls_xr` for the OpenXR practice room. Reach behind a shoulder to pull out the backpack, drag armour and weapons onto the holographic paper doll, or draw directly from either hip. The sack has a weathered canvas body, leather harness and a parchment floor map. The room includes a practice Warden and a climbable ledge. [Controls and launch options](player/vr-controls.md) · [Spatial inventory preview](review/spatial-inventory.jpg) · [Trail sack model sheet](review/trail-sack.jpg)

## Champion, tracked hands and armour

One champion grows through practice as a Fighter, Ninja, Priest and Wizard. Stamina, wounds and carried weight affect movement and combat. Equip head, body, arms and legs independently from 32 outfits. The first-person arms wear the selected sleeves and gauntlets and follow optical finger tracking or Oculus Touch gestures. [Champion rules](combat/champions.md) · [Equipment and combat](combat/equipment.md) · [Armour roster](review/armour-sets.jpg) · [First-person comparison](review/first-person-armour.jpg)

The OpenXR hosts also use Mecha’s prepared JPLSpatial and libmysofa sources, zlib, and the filter bank in its data/hrtf directory. CMake discovers the sibling portable dependency cache, or takes its location via `-DVESPER_IRON_DEPS=/path/to/.deps/src`. Use CMake 3.28 or newer for XR builds.

Build the native tools from this directory with CMake, C++20, the sibling Mecha Hack XR headers, nlohmann/json, OpenXR, Assimp, FLTK 1.4, OpenGL/EGL, Fontconfig, libpng, SDL2, libopus and the X11/GLX development libraries.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
./build/fitting_room
./build/ward_trial
```

Drag each hand in the fitting room, change its gesture and equip different arms to compare fit and defence. The terminal trial runs a single encounter with simulated combat contacts. [Fitting-room controls](player/fitting-room.md) · [Training trial](combat/trial.md) · [OpenXR integration](player/README.md)

## Dungeon and combat asset library

| Collection | Models | Design range | Triangles per model |
|---|---:|---|---:|
| [Ward denizens and apparitions](review/denizens.jpg) | 35 | Salt crab, single-stilt pulpit, spider, book press, many-armed surgeon and towering abbess | 500–2,569 |
| [Nonhumanoid bestiary](review/beasts.jpg) | 32 | Quadrupeds, arthropods, flying, swimming and crawling creatures | 784–2,404 |
| [Melee relics](review/melee.jpg) | 33 archived designs | Fist weapons, forearm guards, reverse hooks, one-handed blades and historical two-hand poles | 180–552 |
| [Ranged relics](review/ranged.jpg) | 32 archived designs | 10 pistols, 9 historical rifles, 10 historical crossbows and 3 occult relics | 288–1,460 |
| [Inventory](review/dungeon.jpg) | 12 active types | Medicine, treatment and repair supplies, lantern and incense, and five cartridge caskets | 44–725 |
| [Dungeon kit](review/dungeon.jpg) | 16 | Two-metre tile, corner, crossing, threshold, gate, stair, pressure plate, fixtures and furniture | 52–1,720 |

The **157 models** contain 129,024 triangles across one instance of each. Each export has one indexed mesh surface, UVs, tinted vertices and a shared pair of 512 × 512 texture atlases. Each of the **67 enemies** has an articulated rig, seven base clips and four wounded takes. Inventory and weapon icons are transparent renders of the shipping models.

The [machine-readable catalog](review/catalog.json) maps stable IDs to paths, names, roles, clips, actual triangle counts, caps and hashes. For a player build, also stage **armour/** and **player/**. Stage **assets/**, **textures/**, **combat/** and **effects/** together for combat playback. All meshes use metres, Y up. Enemy GLBs face +Z, while weapons extend from their grip origins toward −Z. Gallery pieces snap at two-metre intervals. The [chapel fittings](props.md) document original pickup sizes and door clearances. The [audio guide](audio/README.md) covers enemy voices, weapon signatures, player and item foley, eight district beds, the chapel bells and positional playback. The native packager stages **audio/combat/**, **audio/foley/**, **audio/ward_bell.wav** and the compressed adaptive score in **audio/soundstage/score/**. [Listening reel](review/dungeon-sfx.flac)

## Player weapon attacks

The playable equipment pool contains six swords, six polearms, six pistols and six lever-action rifles; the other 41 historical weapons remain in the archive for save migration and art reference. A new descent starts with a sabre and pistol in the hip holsters; holster either to free a hand for runes or reloading.

All **65 weapons** have articulated GLBs. The 33 melee weapons have strike, guard-impact and counter clips. The 32 ranged weapons have fire, intercept, riposte and rearm clips. The grip stays with the controller throughout. The Monastic Fan opens its leaves, the scales swing, crossbow wings and strings flex, and the Vesper Bellows compresses its pleats. [Weapon mechanisms](review/player-workings.webp)

Each melee weapon has a named technique, a swept strike surface and a sequence of signed counter directions. The Sainted Sabre preview shows a scripted hand meeting the Bailiff’s guard line and following its exposed seal through a descending diagonal, a rising diagonal and a lateral stroke. The ranged preview shows an interception and aimed return with the Rose Window. Both are offline demonstrations of the exported assets. [Melee exchange](review/player-melee.webp) · [Ranged exchange](review/oculus-volley.webp)

In classic combat, the player meets the incoming rail with a tracked blade, moves into a volley’s open lane or sends a marked bolt back on a counterstroke. Enemy wind-ups begin on a 100 BPM pulse. The opposing pair shares the attack turn. [Player attack handoff](combat/player-weapons.md) · [Combat markers](effects/README.md) · [Native combat replay](review/combat-phrase.webp)

## Enemy attacks and effects

At one square’s distance, the Latch Bailiff raises its key before sweeping, the Bridle Hound gathers itself for a tackle, and the fixed Widow’s Oculus opens its shutters before firing. Each of the 67 enemies has a primary attack, a movement or defensive fold, a stagger and a counter. The 268 new clips join the original 201. The Last Archivist lifts and drives its platen along the guide rods, and the Organ Votary’s pipe rank rises and recoils on its bed. The held tell, release, exposed target and return to guard have explicit frames at 30 Hz. [Attack poses](review/enemy-attacks.jpg) · [Motion comparison](review/enemy-motion.webp)

The six opening volleys preserve their spatial lanes. Simultaneous bolts travel together and successive waves reach the locked aim plane on separate half-beats. Hollow diamonds mark catchable shots, crossed strokes mark hazards and two forward chevrons mark a return. The effects begin at the animated sockets and stay centred on the simulated projectiles. [Attack handoff](combat/README.md) · [Marker geometry](native/combat_fx.hpp)

## Comparing sizes and grips

The enemy lineup aligns all 67 floor origins, including the authored clearance beneath hovering enemies. Rest heights span 0.60–2.50 m. The weapon lineups align the tracked hand at the same point in each cell. Melee reach varies from an 18 cm fist weapon to a 1.35 m processional trident. The enlarged roster sheets above show individual surfaces and fittings. [Denizens at scale](review/denizen-scale.jpg) · [Melee at scale](review/melee-scale.jpg) · [Ranged at scale](review/ranged-scale.jpg)

Each of the 65 weapon GLBs carries a grip-local combat profile in `meshes[0].extras.vesperCombat`. Melee profiles supply the guard segment and strike disk. Ranged profiles locate the interception disk and aimed return socket. Two-handed profiles include a support grip in metres. The design notes identify the attack tells, grip families and game references. [Denizen anatomy](review/denizen-variety.md) · [Melee grips](review/melee-variety.md) · [Ranged families](review/ranged-variety.md)

## Combat refinement

The [before, rest and tell sheet](review/combat-refinement.jpg) shows the seven assets in the first combat-focused pass. The Latch Bailiff uncovers a wax seal when it raises its key. The Mirrorgraft and Lamp Medusa open their shutters to expose a return target. The Pallbearer Sow plants its hooves and lifts a single long tusk. The Court Seal and Rose Window export their grip-local guard, strike, catch and return contacts for native integration. [Denizens](review/denizen-refinement.md) · [Beasts](review/beast-refinement.md) · [Weapons](review/weapon-refinement.md)

The complete enemy roster carries anatomy specific to each inhabitant. The Cistern Diver’s gill baskets grow through the helmet, the Choir Twin shares a branching windpipe, and each of the Last Visitor’s six elbows pulls a perforated membrane. Wet folds, dull hide and mineral growth share the ward atlas. In the desktop dungeon, their highlights follow the player’s lamp. [Six anatomical changes up close](review/roster-refinement.jpg) · [All 67 enemies at common scale](review/denizen-scale.jpg) · [Ward denizen cues](review/denizen-variety.md) · [Beast design comparisons](review/beast-refinement.md)

The Bridle Hound now loads its haunches and opens a splinted jaw before tackling. The Choir Clam unfolds two scalloped valves around three moving throats. Brindled skin, shell growth bands and wet tissue folds use three cells of the shared colour and ORM atlases. [Compare the earlier exports, revised anatomy and attack poses](review/beast-refinement.jpg)

The **Widow’s Oculus** is a stationary wall ambush. Its fixed housing was generated from an original image and fitted with locally rigged lids and a tracking lens. [Source concept and handoff](reference/oculus/README.md)

Run the following from the repository root to inspect the poses and rebuild the comparison. The first column uses the original review renders from Git commit `1743a66`.

```sh
blender -b --factory-startup --python-exit-code 1 -P tools/check_refinement.py
blender -b --factory-startup --python-exit-code 1 -P tools/render_refinement.py
```

## Production routine

1. Choose a named recipe in library/beasts.py, denizens.py, melee.py, ranged.py or wards.py. Each recipe authors geometry and picks its material swatches. Enemy joints use named pivots and rigid vertex membership. The builder combines pieces into a single surface.
2. Build the surface maps with tools/build_textures.py. The neutral base-color tile carries detail such as seam stitching, chased brass, cracked ceramic, fluted shell growth bands or bone striations. The vertex palette supplies color. The ORM map reserves red for neutral occlusion, green for roughness and blue for metalness. Cylinders unwrap along their axes, ellipsoids along longitude and latitude, and profiles project onto their broad planes. Planar side caps have separate islands. Atlas cells have six duplicated edge texels.
3. Bake the enemy clips. New rigs use **idle**, **advance** and **omen**. The first warden retains **vigil**, **procession** and **knell**. Locomotion uses in-place motion, with controller-owned square travel. The authored attack rotations drive the creature's signature parts. The rig builder retargets the archived Kimodo lateral shift and MotionBricks anticipation curves described in the [motion notes](motion/README.md).
4. Rebuild with the command below and review the rendered sheets at inventory size and one-square encounter distance. Consult the [agent workflow](AGENTS.md) for expanding the roster.

The shared tile atlas, padded UV cells, vertex tint, offline motion sampling, rigid parts and ground/grip pivots follow the earlier Mecha Hack XR production practices. The surface maps and roster designs are original to this project. [Mecha Hack XR art notes](https://github.com/jebot-git/Iron-Soldier-XR/blob/84f4a3445c44adba213eaf38630b4878a8ec225f/docs/MECHA_ART.md)

### Rebuild and verify

Use Blender 5.4, Python 3 with Pillow and NumPy, and the checked-in inputs. For the native smoke test use a C++20 compiler, Assimp, nlohmann/json and the sibling Mecha-Hack-XR headers.

```sh
python3 tools/rebuild.py
python3 tools/build_attacks.py --check
python3 tools/check_enemy_motion.py
python3 tools/build_player_attacks.py --check
blender -b --factory-startup --python-exit-code 1 -P tools/check_weapon_motion.py
c++ -std=c++20 -O2 -I../Mecha-Hack-XR/include native/check_pack.cpp -lassimp -o /tmp/vesper-check
/tmp/vesper-check "$PWD"
blender -b --factory-startup --python-exit-code 1 -P tools/render_review.py
for role in denizen melee ranged; do
    blender -b --factory-startup --python-exit-code 1 -P tools/render_lineup.py -- "$role"
done
python3 tools/contact_sheet.py
python3 tools/roster_sheets.py
```

The player previews use tools/render_player_melee.py and tools/render_player_workings.py. Run them in background Blender with FFmpeg available.

Regenerate the enemy motion sheet and animated comparison with `blender -b --factory-startup --python-exit-code 1 -P tools/render_combat.py`. Regenerate the dungeon-lane preview with `tools/render_volley.py` using the same Blender command and an FFmpeg build with animated WebP support.

For a single roster group, run the Blender build script with its group name, e.g. `blender -b --factory-startup --python-exit-code 1 -P tools/build_library.py -- beasts`. Other groups are `denizens`, `visitor`, `oculus`, `armory` and `wards`. After a deliberate model change, use `python3 tools/audit.py --record` to refresh the catalog and rerun the checker. The default rebuild compares to the recorded catalog.

The native checker loads every GLB into Mecha Hack XR’s actual `iron::WorldMesh` vertex format, resolves its base-color atlas, carries the UVs into native vertices and rotates enemies to native −Z forward. It evaluates the joint hierarchy and inverse bind matrices at eight intermediate poses plus both endpoints of every clip. For held weapons it also checks the Grip transform at every authored frame in native hand coordinates. The offline audit verifies both map bindings, triangle area, UV area, atlas gutters, roster counts, mesh hashes and individual budgets.

For engine integration, cache the two atlas resources once, upload mip chains, keep base color in sRGB and roughness/metalness in linear space. As in Mecha Hack XR, cap the mip chain before unrelated cells bleed into a surface. Use simple collision volumes and split doorway jambs to preserve clearance. The pack has been checked on desktop. PC OpenXR and standalone Quest frame times remain unmeasured.

## Tripo sources

| Source | P2 task | Returned source topology | Generation charge |
|---|---|---|---:|
| Offering font | `1ad392a9-b678-4b32-a754-ed9c6bf82189` | 752 quads and 216 triangles | 100 credits, original pack |
| Last Visitor lantern core | `9be304a3-7750-477c-b75b-462eb7b6b25b` | 522 quads and 226 triangles | 100 credits, expansion |
| Widow’s Oculus housing | `6e086ab2-0c42-43f6-af1c-5ce4b16e5c6e` | 595 quads and 95 triangles | 100 credits, image-to-model refinement |
| Bridle Hound muzzle | `6253fa4c-5935-458e-93c0-0928f6151501` | 423 quads and 306 triangles | 100 credits |
| Pilgrim Lantern reservoir | `e7c2ecdb-971b-4390-b419-df8d1d075048` | 235 quads and 109 triangles | 100 credits |
| Sainted Sabre guard | `171eeb38-8dbb-471d-b720-477300bc3c22` | 187 quads and 207 triangles | 100 credits |

All six use **P2-20260801**. The source FBXs are under `reference/tripo-out/`. Additional generation receipts and previews are kept locally. The Visitor's core is fitted to an original eight-joint hovering rig with six folding arms and a separate pendulum. Local rigging and texturing require no service calls to rebuild. [Visitor plan](reference/visitor-plan.json) · [Offering font plan](reference/tripo-plan.json)

The hound muzzle, lantern reservoir and sabre basket use the archived FBXs through the shared Blender reduction and atlas-fitting recipe. Their final game meshes use 2,459, 725 and 598 triangles respectively. [Native before-and-after renders](review/tripo-fittings.jpg)
