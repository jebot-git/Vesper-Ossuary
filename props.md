# Chapel fittings and inventory

The chapel uses the same cut-glass teardrop on its medicine, key, register and wall lights. Broad blocks of oxblood, tarnished gold and teal enamel distinguish pickups under flat corridor lighting. All six meshes are original and generated from the profiles in `tools/build_props.py`.

| File in `assets/` | Use and attachment | Exported triangles |
| --- | --- | ---: |
| `vesper_tollfork.glb` | First-person tuning iron. Its ivory clapper sits between two unequal tines. Put the origin in the controller grip. The head extends toward glTF −Z and pitches upward. | 440 |
| `mercy_phial.glb` | Restorative dose. Its opaque teal body and garnet seal stay visible beside other pickups. Base pivot, 18.9 cm tall. | 216 |
| `lancet_key.glb` | Chapel lock pickup. The open lancet bow frames a suspended enamel drop. Base pivot at the shaft tip, 18.2 cm tall. | 228 |
| `wake_register.glb` | Pocket inventory of the dead, bound in oxblood with a wax-sealed clasp. Stands upright on its lower edge, 16.9 cm tall. | 200 |
| `vigil_arch.glb` | Freestanding threshold. Place its ground-center origin on a tile boundary with local X along the boundary. Outer width 2 m, crown 2.77 m. Use separate jamb colliders to preserve the opening. | 708 |
| `ward_sconce.glb` | Twin candles cast in an iron bracket. Snap the middle of its backplate to the wall plane, with glTF +Z toward the room. Projects 21.3 cm. Candlelight is painted into the mesh. | 400 |

Each GLB contains one indexed primitive with vertex colors and one opaque material. UV-mapped surface detail and roughness/metalness come from the shared ward textures. Runtime lighting, triggers and collision belong to the consuming scene. The palette and measured geometry budget follow the Mecha Hack XR production brief. The source profiles use independently closed, intersecting pieces for fine fittings. Each finished prop occupies a single mesh.

Rebuild from the repository root with Blender 5.4:

```sh
blender --background --factory-startup --python-exit-code 1 --python tools/build_props.py
```
