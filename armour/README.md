# Armour workshop

The 32 outfits each supply interchangeable head, body, arms and legs. Each slot is an independent textured GLB. Slot origins use the same metre-scale avatar frame. For example, the Bell Verger’s brass hood, bell coat, suspended shoulder bell and boot fittings can each be equipped separately. The Rook Courier carries a feather mantle on its left shoulder. The Organ Sentinel’s pipe ranks rise on both sides. [Full costume sheet](../review/armour-sets.jpg) · [Piece catalogue](catalog.json)

| Slot | Triangles per piece | Skin attachment |
|---|---:|---|
| Head | 228–388 | Head and neck seal |
| Body | 224–440 | Chest, with its hanging tabards and fittings |
| Arms | 604–924 for both arms | Bilateral upper arms, forearms, wrists and palms |
| Legs | 484–680 for both legs | Pelvis, thighs, shins and feet |

An assembled set uses 1,640–2,256 triangles over four surfaces. Each piece uses the shared 512 px armour detail atlas, vertex tint and ward ORM map. The armour atlas adds linked rows, quilt seams and engraved borders to the material swatches. A single atlas pair serves mixed sets. The published meshes carry face-corner UVs, flat normals and rigid skin weights. [Material map](../textures/armour_detail.png)

## Fitting

Mount the avatar at its floor origin. The bind frame is glTF +Y up and −Z forward. Nodes have parent-relative translation and identity bind orientation. A piece’s glTF inverse bind matrices combine with the evaluated joint-to-world transforms for drawing. The arm generator reads the shoulder, elbow, wrist and palm positions directly from the input rig. Left joints carry the `.L` suffix and right joints carry `.R`. [Player rig](../player/rig.json)

The first-person view draws the chosen arms piece over the bare arm and hand skin. Shoulder fittings follow the upper arm, bracers follow the forearm, the cuff follows the wrist and the knuckle plate follows the palm. This leaves the fingers free through their tracked or controller-driven poses. Head, body and legs have separate attachment joints for inventory, inspection and third-person use. Armour weight class, piece mass and localized defence feed the native champion equipment system. [Equipment and encounter balance](../combat/balance.json)

## Rebuild and inspect

Run these commands from the repository root after building the ward atlas and player rig. Python builds and audits the runtime files. Blender renders the four-piece outfits and the shared player hands for the sheet.

```sh
python3 tools/build_armour.py
python3 tools/check_armour.py
python3 tools/render_armour.py
```

The checker compares the published piece hashes, confirms 128 unique indexed meshes, validates UV gutters, texture references, skin weights by joint ownership and triangle budgets, and evaluates a unilateral 72° elbow flex on every sleeve. Headset fit across different arm spans and Quest frame times still need device measurements.
