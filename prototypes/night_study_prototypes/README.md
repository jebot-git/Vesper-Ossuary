# Vesper Ossuary · Six Night Studies — Realistic Saturn / PSX / Dreamcast Rebuild (120 GLBs)

**Pickup status.** The pickup models shown in the six studies are retired design references. The [final inventory](final_lineup/equipment.md#inventory) uses the original game pickups and ammunition.


Browse the curated, model-backed [final floor and equipment lineup](final_lineup/atlas.html). From the repository root, install its local Three.js dependency with `npm ci --prefix tools/three_rhythm`, then start a local server with `python3 -m http.server 8174 --bind 127.0.0.1`. Open `http://127.0.0.1:8174/prototypes/night_study_prototypes/final_lineup/atlas.html`.

Complete realistic, angular, heavily textured **Sega Saturn / PSX / Sega Dreamcast** 3D prototype rebuild of all six visual directions in [`prototypes/six-night-studies/`](../six-night-studies/README.md). Built on the shared [`retro_kit.py`](retro_kit.py) pipeline and calibrated against the [`_style_benchmark/benchmark_render.png`](_style_benchmark/benchmark_render.png) benchmark: **zero UV spheres, zero smooth plastic shading, 4–8 sided chiseled facets, embedded 256×256 gritty NEAREST (`magFilter=9728`) textures, and baked `COLOR_0` Gouraud ambient occlusion** on every single GLB.

Each study expands its 14 baseline painted concepts into a full **20-asset Vesper Ossuary roster** (**8 enemies** including mandatory Mimic and Doppelganger, **6 equipment** adding a two-handed polearm and heavy lever-action/ranged relic while preserving 2 visible torso pockets on every wearable, and **6 items**). Across all 6 studies: **120 / 120 GLBs ≤ 20,000 tris** (**126,826 tris combined**), **120 / 120 embedded NEAREST textures**, **120 / 120 `COLOR_0` Gouraud AO**.

![Six Night Studies Saturn/PSX/Dreamcast Comparison](showcase/six_studies_comparison.png)

[Interactive Retro 3D Showcase](showcase/index.html) · [Aggregated Metrics JSON](showcase/comparison.json) · [6-Way Comparison Plate](showcase/six_studies_comparison.png) · [Style Benchmark](_style_benchmark/benchmark_render.png) · [Original Six Night Studies](../six-night-studies/README.md)

## Launch the Interactive Retro 3D Showcase

From the repository root, start a local HTTP server (uses vendored Three.js at `tools/three_rhythm/node_modules/three/` — no CDN required):

```sh
python3 -m http.server 8174 --bind 127.0.0.1
```

Open `http://127.0.0.1:8174/prototypes/night_study_prototypes/showcase/` to inspect all 120 GLBs across three live console rendering modes:

- **PSX Mode**: Low-res internal render buffer (~240p vertical) + clip-space vertex-grid snap + 5-bit ordered 4×4 Bayer dither post-pass + `THREE.NearestFilter` texels + dense dark horror fog.
- **Sega Saturn Mode**: Hard flat-faceted Gouraud vertex shading + crisp `THREE.NearestFilter` texels + high-contrast moody lantern/sea-green rim dungeon lighting.
- **Sega Dreamcast Mode**: Full-res crisp weathered textures + warm lantern / cold rim dual lighting + atmospheric depth fog.

Includes Study switching (`01`–`06`), **Category** (`Enemy` / `Equipment` / `Item`) and **Origin** (`All` / `Baseline 14` / `Expanded 6`) filters, side-by-side **Concept Split** view against `prototypes/six-night-studies/`, wireframe and 2 m dungeon grid toggles, and live binary/runtime inspection of triangle counts, embedded textures, `NEAREST` samplers, and `COLOR_0` Gouraud AO.

To regenerate `showcase/comparison.json` and `showcase/six_studies_comparison.png`:

```sh
uv run --with pillow python prototypes/night_study_prototypes/showcase/aggregate.py
```

---

## Six-Study Side-by-Side Comparison (120 / 120 NEAREST + Gouraud AO + ≤ 20k Tris)

Shipping catalog baseline (`review/catalog.json`): Enemies median **1,564** (560–2,997), Weapons median **788** (364–2,188), Items median **228** (48–833).

| Study | Premise | Retro Audit (20 GLBs) | Enemies (8) | Equipment (6) | Items (6) | Max GLB | Total Tris | Docs & Plates |
|---|---|---|---:|---:|---:|---:|---:|---|
| **01 · [The Ninth Caisson](01_the_ninth_caisson/DESIGN.md)** | The works were abandoned mid-shift. | 20/20 NEAREST + AO · ≤20k | 726–2,400 (avg 1,632) | 982–1,292 (avg 1,142) | 238–612 (avg 355) | 2,400 | 22,042 | [DESIGN](01_the_ninth_caisson/DESIGN.md) · [Expanded](01_the_ninth_caisson/concepts/expanded_roster.png) · [Overview](01_the_ninth_caisson/renders/hero_overview.png) · [Enemies](01_the_ninth_caisson/renders/lineup_enemies.png) · [Gear](01_the_ninth_caisson/renders/lineup_equipment_items.png) |
| **02 · [Meridian of Needles](02_meridian_of_needles/DESIGN.md)** | In the polar observatory, true north has become an organ. | 20/20 NEAREST + AO · ≤20k | 1,136–2,304 (avg 1,608) | 466–1,264 (avg 733) | 180–554 (avg 326) | 2,304 | 19,212 | [DESIGN](02_meridian_of_needles/DESIGN.md) · [Expanded](02_meridian_of_needles/concepts/expanded_roster.png) · [Overview](02_meridian_of_needles/renders/hero_overview.png) · [Enemies](02_meridian_of_needles/renders/lineup_enemies.png) · [Gear](02_meridian_of_needles/renders/lineup_equipment_items.png) |
| **03 · [Orchard of the Second Mouth](03_orchard_of_the_second_mouth/DESIGN.md)** | A glasshouse bred fruit to replace lost teeth. | 20/20 NEAREST + AO · ≤20k | 1,008–3,544 (avg 1,893) | 400–1,048 (avg 736) | 188–648 (avg 356) | 3,544 | 21,692 | [DESIGN](03_orchard_of_the_second_mouth/DESIGN.md) · [Expanded](03_orchard_of_the_second_mouth/concepts/expanded_roster.png) · [Overview](03_orchard_of_the_second_mouth/renders/hero_overview.png) · [Enemies](03_orchard_of_the_second_mouth/renders/lineup_enemies.png) · [Gear](03_orchard_of_the_second_mouth/renders/lineup_equipment_items.png) |
| **04 · [The Glaze Debt](04_the_glaze_debt/DESIGN.md)** | The kiln keeps firing the outside of each body while the core is still growing. | 20/20 NEAREST + AO · ≤20k | 948–2,028 (avg 1,456) | 708–1,022 (avg 880) | 244–972 (avg 532) | 2,028 | 20,120 | [DESIGN](04_the_glaze_debt/DESIGN.md) · [Expanded](04_the_glaze_debt/concepts/expanded_roster.png) · [Overview](04_the_glaze_debt/renders/hero_overview.png) · [Enemies](04_the_glaze_debt/renders/lineup_enemies.png) · [Gear](04_the_glaze_debt/renders/lineup_equipment_items.png) |
| **05 · [The Velvet Sleep](05_the_velvet_sleep/DESIGN.md)** | Performers in this theatre wake inside the costume that remembers their final pose. | 20/20 NEAREST + AO · ≤20k | 642–3,386 (avg 1,562) | 658–1,036 (avg 816) | 264–532 (avg 401) | 3,386 | 19,794 | [DESIGN](05_the_velvet_sleep/DESIGN.md) · [Expanded](05_the_velvet_sleep/concepts/expanded_roster.png) · [Overview](05_the_velvet_sleep/renders/hero_overview.png) · [Enemies](05_the_velvet_sleep/renders/lineup_enemies.png) · [Gear](05_the_velvet_sleep/renders/lineup_equipment_items.png) |
| **06 · [The Carbon Parish](06_the_carbon_parish/DESIGN.md)** | The parish makes duplicates to replace its dead. | 20/20 NEAREST + AO · ≤20k | 836–2,604 (avg 1,660) | 996–1,492 (avg 1,265) | 228–780 (avg 515) | 2,604 | 23,966 | [DESIGN](06_the_carbon_parish/DESIGN.md) · [Expanded](06_the_carbon_parish/concepts/expanded_roster.png) · [Overview](06_the_carbon_parish/renders/hero_overview.png) · [Enemies](06_the_carbon_parish/renders/lineup_enemies.png) · [Gear](06_the_carbon_parish/renders/lineup_equipment_items.png) |

---

## Mimic, Doppelganger & 2-Pocket Wearable Coverage

| Study | Mimic (Tris · Origin) | Doppelganger (Tris · Origin) | Wearable w/ 2 Torso Pockets (Tris) | Expanded Polearm & Heavy Ranged |
|---|---|---|---|---|
| **01 · The Ninth Caisson** | Decompression Lock-Chest Mimic (`1,550` · expanded) | Equalized Diver Doppelganger (`1,458` · expanded) | Caisson Bib (`1,232`) | Caisson Gaff-Halberd (`1,292`) · Barometric Lever-Rifle (`1,208`) |
| **02 · Meridian of Needles** | Bussola Coffer Mimic (`2,304` · expanded) | True-North Doppelganger (`1,136` · expanded) | Northcoat (`1,264`) | Meridian Transit Halberd (`466`) · Lodestone Lever-Carbine (`746`) |
| **03 · Orchard of the Second Mouth** | Citrus-Cradle Mimic (`2,372` · expanded) | Grafted-Orchard Doppelganger (`1,238` · expanded) | Trellis Mantle (`780`) | Pruning-Crown Halberd (`726`) · Orangery Pip-Rifle (`1,048`) |
| **04 · The Glaze Debt** | Kiln-Sagger Mimic (`1,526` · expanded) | Slip-Cast Doppelganger (`1,418` · expanded) | Sagger Cuirass (`892`) | Kiln-Peel Glaive (`708`) · Pyrometer Carbine (`856`) |
| **05 · The Velvet Sleep** | Costume-Trunk Mimic (`1,680` · expanded) | The Velvet Understudy (`1,622` · expanded) | Eider Gorget (`852`) | Proscenium Shear-Halberd (`686`) · Footlight Lever-Carbine (`1,036`) |
| **06 · The Carbon Parish** | Proof-Box Mimic (`2,604` · expanded) | Galley Twin (`1,768` · baseline) | Folio Jack (`996`) | Imposition Glaive (`1,492`) · Linotype Carbine (`1,352`) |

---

## Original Baseline Concept Plates (`prototypes/six-night-studies/`)

| Study | Original Brief | Encounter | Enemies | Equipment | Items |
|---|---|---|---|---|---|
| **01 · The Ninth Caisson** | [README](../six-night-studies/01-the-ninth-caisson/README.md) | [encounter.png](../six-night-studies/01-the-ninth-caisson/sheets/encounter.png) | [enemies.png](../six-night-studies/01-the-ninth-caisson/sheets/enemies.png) | [equipment.png](../six-night-studies/01-the-ninth-caisson/sheets/equipment.png) | [items.png](../six-night-studies/01-the-ninth-caisson/sheets/items.png) |
| **02 · Meridian of Needles** | [README](../six-night-studies/02-meridian-of-needles/README.md) | [encounter.png](../six-night-studies/02-meridian-of-needles/sheets/encounter.png) | [enemies.png](../six-night-studies/02-meridian-of-needles/sheets/enemies.png) | [equipment.png](../six-night-studies/02-meridian-of-needles/sheets/equipment.png) | [items.png](../six-night-studies/02-meridian-of-needles/sheets/items.png) |
| **03 · Orchard of the Second Mouth** | [README](../six-night-studies/03-orchard-of-the-second-mouth/README.md) | [encounter.png](../six-night-studies/03-orchard-of-the-second-mouth/sheets/encounter.png) | [enemies.png](../six-night-studies/03-orchard-of-the-second-mouth/sheets/enemies.png) | [equipment.png](../six-night-studies/03-orchard-of-the-second-mouth/sheets/equipment.png) | [items.png](../six-night-studies/03-orchard-of-the-second-mouth/sheets/items.png) |
| **04 · The Glaze Debt** | [README](../six-night-studies/04-the-glaze-debt/README.md) | [encounter.png](../six-night-studies/04-the-glaze-debt/sheets/encounter.png) | [enemies.png](../six-night-studies/04-the-glaze-debt/sheets/enemies.png) | [equipment.png](../six-night-studies/04-the-glaze-debt/sheets/equipment.png) | [items.png](../six-night-studies/04-the-glaze-debt/sheets/items.png) |
| **05 · The Velvet Sleep** | [README](../six-night-studies/05-the-velvet-sleep/README.md) | [encounter.png](../six-night-studies/05-the-velvet-sleep/sheets/encounter.png) | [enemies.png](../six-night-studies/05-the-velvet-sleep/sheets/enemies.png) | [equipment.png](../six-night-studies/05-the-velvet-sleep/sheets/equipment.png) | [items.png](../six-night-studies/05-the-velvet-sleep/sheets/items.png) |
| **06 · The Carbon Parish** | [README](../six-night-studies/06-the-carbon-parish/README.md) | [encounter.png](../six-night-studies/06-the-carbon-parish/sheets/encounter.png) | [enemies.png](../six-night-studies/06-the-carbon-parish/sheets/enemies.png) | [equipment.png](../six-night-studies/06-the-carbon-parish/sheets/equipment.png) | [items.png](../six-night-studies/06-the-carbon-parish/sheets/items.png) |
