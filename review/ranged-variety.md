# Ranged armory

Twenty-nine of the 32 designs present a pistol, shouldered rifle or crossbow silhouette in the hand. The three remaining relics carry their aperture above the wrist. Compare the [ranged roster](ranged.jpg) and inspect the tracked-hand data in [ranged_profiles.json](../library/ranged_profiles.json).

| Family | Count | Dimensions at common grip scale | Identifying examples |
|---|---:|---|---|
| Pistol | 10 | 0.306–0.497 m long | Baroness Glass has a slender crystal nose and open guard. Tide Conch curls a broad ivory shell above the palm. The four ossified prongs of Sigil Fingers spread across the hand. |
| Rifle | 9 | 0.795–1.365 m long | Witness Spindle has an open shoulder stock and a long gilt fork. The five pipes of Abbey Positive step down from the centre. Fog Horn ends in a broad bell. |
| Crossbow | 10 | 0.459–0.807 m wide | Pilgrim’s Shell has short scalloped wings. Writ of Storms steps outward in sharp angles. The Hypnotist’s Plumb hangs a brass weight below each drooping tip. |
| Occult relic | 3 | 0.448–0.556 m tall | The planets of Mortuary Orrery follow a tilted brass orbit. Circuit Censer hangs its vessels beside the opening. Rose Window frames the target in red and green glass. |

The pistol and rifle families use the contrast between a hunter’s compact sidearm and the broad end of a long arm seen in *Bloodborne*. Ecclesiastical wood, ceramic, bone and glass identify the different workshops. [Hunter’s arsenal](https://www.bloodborne-wiki.com/p/in-game-galleries.html)

The crossbows take their lateral silhouette from the action-hand equipment of *Dungeon Master*, the crossbow illustration in *The Chaos Editor* booklet for *Chaos Strikes Back*, and the missile weapons in *Legend of Grimrock*. Their forms emphasize different materials and outlines, from stretched storm-metal to parchment leaves. [Dungeon Master manual](https://www.mocagh.org/ftl/amiram-dm-manual.pdf) · [The Chaos Editor booklet](https://www.mocagh.org/ftl/csbeditor.pdf) · [Grimrock equipment gallery](https://www.gamebanshee.com/legendofgrimrock/equipment.php)

## Tracked-hand use

The palm sits at the local origin in every mesh. Rifles and crossbows also carry a support point in their leather foregrip. Each near aperture outlines a projectile catch plane. The far aperture identifies the weak-point return direction. Both sights share the forward axis, local −Z in glTF. The profile contains the catch radius in metres. Rose Window retains its original disk, socket and geometry.

## Verification

An isolated Blender export of all 32 assets passed the repository GLB audit, including one primitive per weapon, shared albedo and ORM textures, valid atlas triangles and embedded combat data. Triangle counts range from 288 to 1,460 against a per-weapon budget of 2,000. The geometry check traced a clear forward ray from behind every grip through both sights. Each palm and all 19 support points landed within 36 mm of a mesh surface. Length and span measurements above use one metre scale throughout. The meshes are ready for native prototype evaluation. Tracked-controller comfort and sight acquisition still require a headset session.
