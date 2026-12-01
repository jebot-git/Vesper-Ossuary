# Night Study final lineup

This model-backed art selection assigns four typical residents to each of the eight districts. Pip Widow and Warp Choir can also appear in any district. The mimic is one special enemy with eight local disguises. The other special, the doppelganger, takes its appearance from the player. Together they fill the 36 enemy slots.

[Resident model gallery](residents.jpg) · [Equipment and pickups](equipment-items.jpg) · [Chests and mimics](containers.jpg) · [Open the 3D atlas](atlas.html) · [Floor casting and containers](floors.md) · [Equipment and inventory](equipment.md) · [Machine-readable roster](roster.json)

To see a rare visitor in the atlas, choose **Quarantine Close**, expand **Sample an ordinary encounter**, select **Exit threshold**, enter seed **24** and draw. **Stilts at Midnight** crosses in from the Anatomical Theatre. Reusing the seed repeats the draw.

Start a local HTTP server from the repository root and open `/prototypes/night_study_prototypes/final_lineup/atlas.html`. The [showcase setup](../README.md) includes the command and Three.js dependency. The Markdown catalogues also link directly to the GLBs for import into a DCC tool.

| Floor | District | Signature resident | Coffer |
| --- | --- | --- | --- |
| 1 | Quarantine Close | [The Counterpane](../05_the_velvet_sleep/glb/the_counterpane.glb) | Traveling Effects Trunk |
| 2 | Anatomical Theatre | [Drip Aunt](../04_the_glaze_debt/glb/drip_aunt.glb) | Instrument Sterilizer |
| 3 | Cinder Pumpworks | [Bellied Draw](../04_the_glaze_debt/glb/bellied_draw.glb) | Boiler Charge Sagger |
| 4 | Winter Conservatory | [False Harvest](../03_orchard_of_the_second_mouth/glb/false_harvest.glb) | Propagation Cradle |
| 5 | Flooded Chancel | [The Long Equalizer](../01_the_ninth_caisson/glb/the_long_equalizer.glb) | Drowned Offering Locker |
| 6 | Astral Scriptorium | [Aurora Yoke](../02_meridian_of_needles/glb/aurora_yoke.glb) | Transit Instrument Case |
| 7 | Mourning Viaduct | [Declination Ox](../02_meridian_of_needles/glb/declination_ox.glb) | Pallbearer's Transit Trunk |
| 8 | Inverted Reliquary | [The Last Impression](../06_the_carbon_parish/glb/the_last_impression.glb) | Chained Impression Shrine |

## Handoff scope

The atlas loads the selected enemy and equipment GLBs from the six model studies and the original pickups from the native asset directories. Each of the 32 typical residents has a single home district. The two roaming residents add a low scout and a tall caller to every district’s encounter pool. At a shared threshold, an ordinary encounter has a 1-in-32 chance of drawing a visitor from the district on the other side. The atlas can sample each of the three positions from a reproducible seed. A signature is the resident to stage at that floor's landmark. The floor pages distinguish its supporting cast and the shapes to read during combat. The Hem Shark and Decker stay in the source showcase as reserves because their silhouettes overlap selected residents.

The chosen weapons cover six swords, six sidearms, six polearms and six rifles. Six original four-layer armour sets (24 individual pieces), the original Trail Sack and one study waist rig complete the equipment selection. The Night Study armour and backpack replacements are retired. Pickups use the seven legacy inventory items and the five original ammunition loads. The Night Study pickup reworks are retired. Example kits mix studies by grip silhouette, material and purpose.

The six sidearms have animated cylinder studies. Select one in the atlas and play its breech action to inspect the open and closed fit. The [sidearm pose sheet](pistols/breech-poses.jpg) shows each fit closed, open and returned. The selected melee weapons use the grip axis for the blade or spearhead and retain their authored side hooks and guards. The study weapons still need production sockets to replace native weapons. The resident meshes and proposed encounter tells are art references for that integration.

Pickup IDs and effects follow the existing game. The original armour and backpack use their existing player bindings. Chest pairs have an independently rebuildable [model index](containers/index.json). The hidden encounters are documented here for artists and encounter designers.
