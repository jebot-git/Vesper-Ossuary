# Vesper Ossuary

A plague infirmary beneath a chapel still keeps its rounds. Its warden wears the ward bell in place of a head. The player carries a fork tuned to the same bell and can recover a dose of medicine, the ward key and the register of the dead.

![First-person encounter in the infirmary](review/encounter.jpg)

Production targets a custom C++ engine based on Mecha Hack XR. Godot is confined to initial prototyping. [Asset contact sheet](review/asset-sheet.jpg) · [Warden motion sources and clips](motion/README.md)

## Pack

Nine engine-neutral GLBs share a two-metre grid and real-world scale. A complete set totals 6,912 triangles. All nine have one vertex-colored surface apiece and use no textures. The glTF files use Y up. The warden faces +Z and the held weapon points toward −Z. The three mono audio cues can be positioned at the warden, the ward clock or an interactive fitting.

| Asset | Role | Triangles |
|---|---|---:|
| Bell-headed warden | Skinned enemy with vigil, procession and knell clips | 2,340 |
| Vesper tollfork | Grip-centered fantasy weapon | 440 |
| Mercy phial | Restorative pickup | 216 |
| Lancet key | Ward access | 228 |
| Wake register | Inventory clue | 200 |
| Vigil arch | Freestanding threshold | 708 |
| Ward sconce | Wall-mounted candle pair | 400 |
| Gallery bay | Repeatable vaulted passage, floor at zero, snap every 2 m along Z | 660 |
| Offering font | Waist-high shrine | 1,720 |

Runtime models live in [assets](assets/), transparent equipment and pickup art in [icons](icons/), and the [audio guide](audio/README.md) describes the clock, warning and interaction cues. The [prop catalog](props.md) gives grips and placement. The [measured catalog](review/catalog.json) records triangle counts, byte sizes, surfaces, clips and hashes.

## Rebuild and verify

Run from this repository with Blender 5.4, Python 3, Pillow, a C++20 compiler, Assimp development headers and library, nlohmann/json, and a sibling Mecha-Hack-XR checkout. The render uses CPU Cycles. Mesh and icon rebuilds use checked-in inputs. The native check compiles against the sibling engine headers.

```sh
for group in build_props build_font build_gallery_bay build_warden; do
    blender -b --factory-startup --python-exit-code 1 -P "tools/$group.py" || exit 1
done
python3 tools/audit.py
c++ -std=c++20 -O2 -I../Mecha-Hack-XR/include native/check_pack.cpp -lassimp -o /tmp/vesper-check
/tmp/vesper-check "$PWD"
blender -b --factory-startup --python-exit-code 1 -P tools/render_review.py
python3 tools/contact_sheet.py
```

The native desktop checker assembles every GLB into the actual Mecha Hack XR `iron::WorldMesh` type. It converts the warden to native −Z forward, samples each clip through its bone hierarchy and inverse bind matrices, and checks motion and seam displacement. This exercises native data interchange. Game-side batching, animation playback and OpenXR device qualification belong to the production engine. For an additional prototype import check, run `godot --headless --path tools/import_check --script res://check.gd -- "$PWD"/assets/*.glb`. Blender renders the encounter at 1.56 m eye height and exports individual asset views. The shot's area lights are presentation lighting. Reuse baked lighting or simple local lighting in the game. PC and Quest OpenXR device timing remains to be measured.

## Production sources

The artists used Mecha Hack XR's meter-scale geometry, grip and ground pivots, broad vertex-colored facets, isolated presentation transforms and offline motion retargeting. The rendering tools reconstruct the encounter from the same files a game loads. [Mecha Hack XR art notes](../Mecha-Hack-XR/docs/MECHA_ART.md)

The offering font came from a single approved Tripo P2 text-to-model call, billed at 100 credits. The bare FBX has 752 quads and 216 triangles. The local converter seats it on the floor at 0.88 m high and assigns the palette. The other meshes are locally authored. The original FBX, preview and generation receipt accompany the [Tripo plan](reference/tripo-plan.json). The [agent workflow](AGENTS.md) covers future production, validation and headset handoff.
