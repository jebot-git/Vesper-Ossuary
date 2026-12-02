# Vesper Ossuary — Alternate Enemy Rosters (Concept Art & PSX/Saturn 3D Pack)

Six cohesive, strictly **humanoid** alternate enemy rosters exploring *Silent Hill* clinical/anatomical body horror × *Bloodborne* gothic liturgy on Vesper Ossuary's **2.0 m square dungeon grid** (flat-shaded faceted PSX/Saturn geometry, Gouraud vertex-color crevice AO, 256×256 NEAREST 5-bit Bayer-dithered textures, and ≤ 5,000 triangles per exported model).

- **Interactive 6-Way Concept & 3D Sheet Gallery:** [showcase/index.html](showcase/index.html) (18 painterly concept plates + 6 headless Blender 5.2.1 3D contact sheets, roster tabs, plate-type filter, lightbox, and archetype briefs)
- **Interactive Three.js 3D PSX/Saturn Viewer (GLB + MD3):** [showcase/viewer3d.html](showcase/viewer3d.html) (all 30 enemies — toggle **Rigged T-Pose GLB** with bone overlay vs **Animated 60-frame MD3** with `idle`/`walk`/`attack`/`guard`/`death` clips, `tag_head`/`tag_weapon`/`tag_weakpoint` gizmos, and 320×240 PSX pixelation)

---

## 6-Way Roster Comparison (30 Humanoid Enemies)

| # | Roster | Theme & Lineage (*Silent Hill* × *Bloodborne*) | 5 Humanoid Archetypes (Skirmisher / Ranged / Duelist / Brute / Boss) | Boss Weak Point | Brief, Plates & 3D Sheet |
| --- | --- | --- | --- | --- | --- |
| **01** | **The Sanatorium Choir** | Clinical ward body horror × Healing Church liturgy (*SH2* Bubble Head Nurse, *SH4* Twin Victim × *BB* Choir, Church Doctor, Vicar Amelia) | Suture-Veiled Orderly · Tracheotomy Cantor · Speculum Duelist · IV-Candelabra Warden · **Conjoined Choir-Matron** | Exposed backlit pleural membrane & pulsing choir-heart inside hinged brass ribcage | [ROSTER.md](01_sanatorium_choir/ROSTER.md) · [lineup](01_sanatorium_choir/lineup.png) · [duelist](01_sanatorium_choir/hero_duelist.png) · [boss](01_sanatorium_choir/hero_boss.png) · [3D sheet](01_sanatorium_choir/models_contact.png) |
| **02** | **The Reliquary Penitents** | Surgical-restraint martyrdom × Flagellant church orders (*SH* Pyramid Head, Closer × *BB* Hemwick Flagellant, Church Servant, Martyr Logarius) | Bell-Helm Flagellant · Thurible-Cage Acolyte · Rib-Bolted Halberdier · Iron-Maiden Carrier · **Ossuary Confessor** | Suspended crimson pendulum heart swinging inside hollow ribbed brass chest cage | [ROSTER.md](02_reliquary_penitents/ROSTER.md) · [lineup](02_reliquary_penitents/lineup.png) · [duelist](02_reliquary_penitents/hero_duelist.png) · [boss](02_reliquary_penitents/hero_boss.png) · [3D sheet](02_reliquary_penitents/models_contact.png) |
| **03** | **The Waxwork Anatomists** | Articulated mannequins × Victorian gothic surgical theatre (*SH2* Mannequin, Nurse × *BB* Research Hall Patients, Lady Maria, Anatomical Venuses) | Articulated Ecorche · Specimen-Jar Injector · Caliper-Limb Dissector · Tallow-Crowned Sawbones · **The Anatomical Venus** | Backlit translucent heart-vital core behind unfolded hinged brass rib-doors | [ROSTER.md](03_waxwork_anatomists/ROSTER.md) · [lineup](03_waxwork_anatomists/lineup.png) · [duelist](03_waxwork_anatomists/hero_duelist.png) · [boss](03_waxwork_anatomists/hero_boss.png) · [3D sheet](03_waxwork_anatomists/models_contact.png) |
| **04** | **The Belltower Huntsmen** | Ashen plague-warden body horror × Yharnam hunters (*SH* Lying Figure, Pyramid Head × *BB* Saw-Cleaver & Rifle Huntsmen, Gehrman/Gascoigne) | Crooked-Hood Stalker · Lantern-Barrel Musketeer · Bone-Cleaver Huntsman · Clapper-Arm Bellringer · **The First Plague-Warden** | Cracked brass greatbell embedded inside wide splayed ribcage | [ROSTER.md](04_belltower_huntsmen/ROSTER.md) · [lineup](04_belltower_huntsmen/lineup.png) · [duelist](04_belltower_huntsmen/hero_duelist.png) · [boss](04_belltower_huntsmen/hero_boss.png) · [3D sheet](04_belltower_huntsmen/models_contact.png) |
| **05** | **The Cistern Drowned** | Bloated shroud-bound surgical horrors × Fishing Hamlet under-infirmary (*SH2* Lying Figure, Flesh Lip × *BB* Fishing Hamlet Villagers, Orphan of Kos) | Shroud-Bound Drifter · Phial-Lung Spitter · Gaff-Hook Dredger · Brass-Helm Diver · **The Cistern Matriarch** | Swollen backlit translucent glass-ribbed abdomen sac behind sutured shroud | [ROSTER.md](05_cistern_drowned/ROSTER.md) · [lineup](05_cistern_drowned/lineup.png) · [duelist](05_cistern_drowned/hero_duelist.png) · [boss](05_cistern_drowned/hero_boss.png) · [3D sheet](05_cistern_drowned/models_contact.png) |
| **06** | **The Vesper Bridegrooms** | Funeral & bridal grotesque × Cainhurst aristocracy (*SH* Nurse, Twin Victim, Mary × *BB* Bound Widow, Bloody Crow of Cainhurst, Lady Maria) | Veil-Stitched Mourner · Candelabra-Needle Valet · Split-Clavicle Fencer · Coffin-Lintel Pallbearer · **The Porcelain Bridegroom** | Open velvet-framed brass heart-locket cavity in split sternum (paired with hinged porcelain jaw) | [ROSTER.md](06_vesper_bridegrooms/ROSTER.md) · [lineup](06_vesper_bridegrooms/lineup.png) · [duelist](06_vesper_bridegrooms/hero_duelist.png) · [boss](06_vesper_bridegrooms/hero_boss.png) · [3D sheet](06_vesper_bridegrooms/models_contact.png) |

---

## PSX / Saturn 3D Model Pipeline (Three.js + Blender 5.2.1)

Every one of the 30 archetypes is authored in `0N_<slug>/build_models.mjs` on top of the shared Three.js + Blender toolkit in [shared/](shared/):

- **[shared/psx_kit.mjs](shared/psx_kit.mjs)**: Headless Node + Three.js (`tools/three_rhythm/node_modules/three`) PSX/Saturn modeling kit.
  - Builds faceted 4–8 sided geometry with hard-creased normals, Gouraud vertex-color crevice AO, and a self-contained embedded 256×256 `NEAREST`-filtered 5-bit Bayer-dithered pixel-art atlas.
  - Exports **Rigged T-Pose `.glb`** (glTF 2.0 binary, 24–27 bone humanoid `THREE.Skeleton` with `JOINTS_0`/`WEIGHTS_0`, strict horizontal T-pose, 970–2,466 triangles — well under the 5,000-triangle cap).
  - Exports **Animated `.md3`** (binary Quake 3 `IDP3` v15, 60 baked frames across 5 clips × 12f: `idle`, `walk`, `attack`, `guard`, `death`, quantized Z-up `int16` vertices + spherical normals, and 3 animated attachment tags: `tag_head`, `tag_weapon`, `tag_weakpoint`, plus `animations.json`).
- **[shared/verify_3d.py](shared/verify_3d.py)**: Structural validator checking glTF 2.0 headers, skins, attributes, `NEAREST` sampler, T-pose aspect ratio, triangle cap, and `IDP3` v15 frame counts, tags, indices, and non-zero vertex motion in all 5 clips.
- **[shared/blender_psx_pass.py](shared/blender_psx_pass.py)**: Headless **Blender 5.2.1 LTS** (`/home/blux/blender-5.2.1-linux-x64/blender --background`) importer and contact-sheet renderer that verifies every `.glb` armature imports cleanly and stages all 5 enemies per roster at common scale in candlelit + cool-teal lighting (`0N_<slug>/models_contact.png`).

### Rebuilding & Verifying All 30 Models

```bash
# Rebuild + structurally verify all 30 GLB+MD3 pairs:
./prototypes/enemy_rosters/build_all_3d.sh

# Verify existing 30 models without rebuilding:
./prototypes/enemy_rosters/build_all_3d.sh --verify

# Rebuild + verify + re-render all 6 Blender 5.2.1 3D contact sheets:
./prototypes/enemy_rosters/build_all_3d.sh --blender
```

---

## Opening the Interactive Gallery & 3D Viewer

Serve the repository root over HTTP so all relative models, textures, and Three.js ES modules resolve cleanly:

```bash
python3 -m http.server 8000
```

Then open:

```text
http://localhost:8000/prototypes/enemy_rosters/showcase/index.html
http://localhost:8000/prototypes/enemy_rosters/showcase/viewer3d.html
```
