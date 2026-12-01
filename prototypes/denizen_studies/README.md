# Humanoid denizens

[Open the illustrated field atlas](index.html) · [Twelve landmark paintings](landmarks.webp) · [Common-scale humanoid line-up](humanoid-lineup.webp) · [Floor casting manifest](casting.json)

Twelve humanoid body-horror casts occupy the eight-floor dungeon. The rib cage, pelvis, face and hands establish a human outline. Each collection distorts that outline through its own occupations, grafts and ways of bearing weight. Choose a collection in the atlas, then jump to a floor, the roaming cast, or the landmark motion study. Each creature’s plate opens at full resolution. The pages work from disk with no web server.

## Casting

Each collection has **36 enemy identities**. Four locals belong to each of eight floors, with the landmark counted among those four. A scout and a caller roam all floors. A doppelganger appears at mirrors. One mimic species uses a different container disguise on each floor. This yields **43 illustrated forms per collection** and **516 plates** across the branch.

The [casting manifest](casting.json) maps every local, roamer, double and disguise to its plate number. Its encounter rules follow the [existing casting study](../night_study_prototypes/final_lineup/floors.md). At a shared threshold an ordinary slot can borrow a neighbouring non-landmark resident on a 1-in-32 draw. After the visitor draw, one in six ordinary slots draws a roamer. Mirror and container events occupy their own fixtures.

## Reading the art

Each numbered plate shows front, right, back and left orthographic views of one editable maquette. All four views share a metric scale, with a scale bar in the lower left. Use the measurements to compare a design with the two-metre encounter grid. For the standard read, place the viewer in square (0, 0) and the resident, mirror, or disguised container in the next square (0, 1).

The notes beside each plate describe anatomy, locomotion, and the tell, strike and opening. Each collection also develops one landmark through three gait poses and three attack poses. The six poses share a framing and floor line. Landmark paintings explore skin, bone and material finishes over those sculptural briefs. They are visual interpretations of the blockouts. The source recipes are concept geometry and poses, suitable for selecting a direction before production sculpting or animation.

## Sources and reproduction

The [articulated figure](sets/humanoid.py) supplies metre-scale anatomy, fingers and attachment landmarks through each key pose. The authored recipes in [sets](sets) generate the JSON part descriptions, floor names, concept text and articulated poses. Coordinates are in metres with Y up, X right and Z forward. The landmark paintings were generated with the built-in ImageGen tool from rendered maquette references; the [paintings directory](paintings) contains the finished images and exact prompts. All view plates and pose strips are local Blender renders from the corresponding recipe.

From this directory, run the following with Blender 5.2, Python 3 and Pillow. Use a fresh temporary directory for the raw renders.

```sh
python3 sets/a.py
python3 sets/b.py
python3 sets/c.py
blender -b --factory-startup --python-exit-code 1 -P render.py -- sets/*.json --dest /tmp/denizen-plates
python3 publish.py /tmp/denizen-plates --fonts /path/to/liberation-fonts
```

The font directory option selects Liberation Serif, Sans and Mono for plate lettering. Omit it to use the available Pillow fonts. Publishing validates the population, geometry, pose count and framing of every rendered view.

## Downloadable models

Each numbered plate and each landmark pose links to two exports. GLBs embed the collection’s skin and use metres, Y up, with the character facing +Z. MD3s use one static frame, Z up, +X forward and 32 units per metre. Copy the collection’s `models/denizens/NN/skin.tga` with its MD3s, keeping that relative path under the asset root. Each landmark’s three gait poses and three attack poses are separate snapshots, including grafts that change topology between poses.

The [export manifest](models/manifest.json) maps collection, plate or pose, model name, paths and triangle count. Rebuild all 516 form pairs and 72 pose pairs by running `blender -b --factory-startup --python-exit-code 1 -P export_models.py` from this directory. The exporter evaluates the same part profiles and pose transforms as the four-view renderer and assigns more geometry to larger anatomical features.
