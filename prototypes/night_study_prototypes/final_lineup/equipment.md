# Equipment and inventory

The original [Trail Sack](../../../player/trail-sack.glb) carries provisions and the lantern; the study [Plummet Belt](../02_meridian_of_needles/glb/plummet_belt.glb) provides the selected waist-rig concept. All armour uses the six original four-layer game sets and their existing attachment points. One-handed weapons can mix across studies. Polearms and lever rifles use both hands.

## Paired loadouts

| Kit | Original armour | Sword | Sidearm |
| --- | --- | --- | --- |
| Ward runner | [Candle Novice](../../../armour/assets/candle_novice/body.glb) | [Seamstress Moon](../05_the_velvet_sleep/glb/seamstress_moon.glb) | [Offset Palm](./pistols/offset_palm.glb) |
| Theatre surveyor | [Blind Suturer](../../../armour/assets/blind_suturer/body.glb) | [Dipfoil](../02_meridian_of_needles/glb/dipfoil.glb) | [Napbreaker](./pistols/napbreaker.glb) |
| Boiler tender | [Gate Custodian](../../../armour/assets/gate_custodian/body.glb) | [Craquelure Edge](../04_the_glaze_debt/glb/craquelure_edge.glb) | [Breathmark Pistol](./pistols/breathmark_pistol.glb) |
| Glasshouse scout | [Reliquary Escort](../../../armour/assets/reliquary_escort/body.glb) | [Pith Sabre](../03_orchard_of_the_second_mouth/glb/pith_sabre.glb) | [Grafting Knuckle](./pistols/grafting_knuckle.glb) |
| Chancel salvage hand | [Gutter Lamplighter](../../../armour/assets/gutter_lamplighter/body.glb) | [Tideglass Hanger](../01_the_ninth_caisson/glb/tideglass_hanger.glb) | [Soot Cup](./pistols/soot_cup.glb) |
| Transit officer | [Moon Paladin](../../../armour/assets/moon_paladin/body.glb) | [Chase Blade](../06_the_carbon_parish/glb/chase_blade.glb) | [Azimuth Palm](./pistols/azimuth_palm.glb) |

## Swords

| Model | Selection and fitting |
| --- | --- |
| [Tideglass Hanger](../01_the_ninth_caisson/glb/tideglass_hanger.glb) | The translucent crescent catches side light through a broad draw cut. |
| [Dipfoil](../02_meridian_of_needles/glb/dipfoil.glb) | The narrow diamond point and eccentric ring give the thrust specialist a precise tip and a clear wrist line. |
| [Pith Sabre](../03_orchard_of_the_second_mouth/glb/pith_sabre.glb) | A broad leaf belly and curled rind guard make a close diagonal cut legible even in greenhouse clutter. |
| [Craquelure Edge](../04_the_glaze_debt/glb/craquelure_edge.glb) | The short slab of cracked ceramic gives a heavy, deliberate cleaving stroke a compact silhouette. |
| [Seamstress Moon](../05_the_velvet_sleep/glb/seamstress_moon.glb) | A crescent tip and open shuttle guard mark a hooked return cut after a guard. |
| [Chase Blade](../06_the_carbon_parish/glb/chase_blade.glb) | The long rectangular opening leaves daylight in the edge-on view and frames a measured horizontal sweep. |

## Pistols

[View the six pistols in the native renderer](../../../review/final-pistols.jpg).

The native client uses these six designs in both graphics modes. The rest and motion cookers retain the original inventory keys for save compatibility. They keep the grip fixed, move the cylinder and cradle together when opening, and index the cylinder one chamber at a time. The native material atlas retains the original UVs, albedo, roughness and metallic response. After editing a pistol in Blender, rerun `tools/export_final_pistol_controls.py` with Blender in background mode, then run `python3 tools/build_player_attacks.py`, `python3 tools/cook_controls.py` and `python3 tools/cook_weapon_motion.py`.

All six animated sidearm GLBs in `./pistols/` are built via `./pistols/build.py` on the `4 → 5 → 6 → 8 → 10 → 12` fluted-cylinder revolver progression with per-capacity `breech_open` NLA clips (frames 1–40: clean lateral swing-out + exact single-chamber index rotation, `0` closed/open frame-vs-cylinder clips). Each pistol has been slimmed down with oversized decorations removed, featuring an ergonomic `16°` raked grip (`~28–31 mm` palm width) with metal backstrap and pommel, a fully enclosed trigger guard with curved centered trigger, a 12 o'clock top-chamber-aligned barrel with forcing cone, and a **100% unobstructed sightline** from rear notch sight to front blade sight.

| Model | Capacity | Chamber radius | Index step | Tris | Bespoke Study silhouette & fitting |
| --- | ---: | ---: | ---: | ---: | --- |
| [Breathmark Pistol](./pistols/breathmark_pistol.glb) | 4 rds | `0.0145 m` | `90°` (`tau/4`) | 2,182 | Study 01 caisson: stubby riveted iron/copper vented shroud, 7-bolt muzzle collar, low right-cheek cyan gauge, rubber-wrapped grip & brass pommel ring. |
| [Azimuth Palm](./pistols/azimuth_palm.glb) | 5 rds | `0.0140 m` | `72°` (`tau/5`) | 2,216 | Study 02 meridian: long 0.21 m skeletonized silver/ivory barrel with twin magnetic guide rods, flush right-cheek brass compass dial, ink-blue felt grip & lanyard loop. |
| [Grafting Knuckle](./pistols/grafting_knuckle.glb) | 6 rds | `0.0160 m` | `60°` (`tau/6`) | 1,840 | Study 03 orchard: full wrap-around organic bone & verdigris knuckle-bow guard, fluted bone/copper barrel, under-barrel pruning-hook lug & split lower calyx muzzle. |
| [Soot Cup](./pistols/soot_cup.glb) | 8 rds | `0.0185 m` | `45°` (`tau/8`) | 2,812 | Study 04 glaze debt: stout octagonal cracked-porcelain & iron kiln barrel with restrained flared soot-cup muzzle, cobalt cheek panels, ember slits & 4-rib ceramic grip. |
| [Napbreaker](./pistols/napbreaker.glb) | 10 rds | `0.0210 m` | `36°` (`tau/10`) | 2,072 | Study 05 velvet sleep: long tapered silver Victorian duelling barrel, 7-rib scalloped brass/velvet under-barrel theatre fan, swept saw-handle velvet grip & pearl pommel. |
| [Offset Palm](./pistols/offset_palm.glb) | 12 rds | `0.0225 m` | `30°` (`tau/12`) | 2,408 | Study 06 carbon parish: heavy slab-sided rectangular iron printing-press block barrel, twin brass type-bar registration rails, compact recoil weight & newsprint-slate grip. |

## Polearms

| Model | Selection and fitting |
| --- | --- |
| [Caisson Gaff-Halberd](../01_the_ninth_caisson/glb/caisson_gaff_halberd.glb) | The long salvage hook and opposite axe edge give the two-hand arc a clear leading side. |
| [Meridian Transit Halberd](../02_meridian_of_needles/glb/meridian_halberd.glb) | Its transit ring and straight surveying shaft draw a precise line through the guard rotation. |
| [Pruning-Crown Halberd](../03_orchard_of_the_second_mouth/glb/pruning_crown_halberd.glb) | Branching pruning iron puts visual weight at the crown while the wrapped grips remain distinct. |
| [Kiln-Peel Glaive](../04_the_glaze_debt/glb/kiln_peel_glaive.glb) | The broad kiln-peel blade makes the slowest overhead sweep easy to follow against dark brick. |
| [Proscenium Shear-Halberd](../05_the_velvet_sleep/glb/proscenium_halberd.glb) | The tailor's shears make an open V that remains visible through a two-hand spin. |
| [Imposition Glaive](../06_the_carbon_parish/glb/imposition_glaive.glb) | An open chase and sweeping paper guide make a broad hooked attack read through its negative space. |

## Lever rifles

| Model | Selection and fitting |
| --- | --- |
| [Barometric Lever-Rifle](../01_the_ninth_caisson/glb/barometric_lever_rifle.glb) | Twin pressure vessels and a brass cocking loop establish the lane for a two-hand return shot. |
| [Lodestone Lever-Carbine](../02_meridian_of_needles/glb/lodestone_carbine.glb) | The angular magnetite receiver and felt stock contrast with the thin red sighting accents. |
| [Orangery Pip-Rifle](../03_orchard_of_the_second_mouth/glb/orangery_pip_rifle.glb) | The root-wood stock and bone cylinder keep the botanical long arm recognisable beside the pod pistol. |
| [Pyrometer Carbine](../04_the_glaze_debt/glb/pyrometer_carbine.glb) | A bright under-lever and furnace surfaces give the cycling motion a readable hot accent. |
| [Footlight Lever-Carbine](../05_the_velvet_sleep/glb/footlight_carbine.glb) | A charred stock and theatrical brasswork concentrate attention on the sight and moving loop. |
| [Linotype Carbine](../06_the_carbon_parish/glb/linotype_carbine.glb) | The offset twin barrels and heavy press body give the last long arm a broad mechanical profile. |

## Original four-layer armour

Each set uses its original head, body, arms and legs GLBs. The body provides two usable pockets.

| Set | Head | Body | Arms | Legs |
| --- | --- | --- | --- | --- |
| Candle Novice | [Head](../../../armour/assets/candle_novice/head.glb) | [Body](../../../armour/assets/candle_novice/body.glb) | [Arms](../../../armour/assets/candle_novice/arms.glb) | [Legs](../../../armour/assets/candle_novice/legs.glb) |
| Gutter Lamplighter | [Head](../../../armour/assets/gutter_lamplighter/head.glb) | [Body](../../../armour/assets/gutter_lamplighter/body.glb) | [Arms](../../../armour/assets/gutter_lamplighter/arms.glb) | [Legs](../../../armour/assets/gutter_lamplighter/legs.glb) |
| Blind Suturer | [Head](../../../armour/assets/blind_suturer/head.glb) | [Body](../../../armour/assets/blind_suturer/body.glb) | [Arms](../../../armour/assets/blind_suturer/arms.glb) | [Legs](../../../armour/assets/blind_suturer/legs.glb) |
| Reliquary Escort | [Head](../../../armour/assets/reliquary_escort/head.glb) | [Body](../../../armour/assets/reliquary_escort/body.glb) | [Arms](../../../armour/assets/reliquary_escort/arms.glb) | [Legs](../../../armour/assets/reliquary_escort/legs.glb) |
| Gate Custodian | [Head](../../../armour/assets/gate_custodian/head.glb) | [Body](../../../armour/assets/gate_custodian/body.glb) | [Arms](../../../armour/assets/gate_custodian/arms.glb) | [Legs](../../../armour/assets/gate_custodian/legs.glb) |
| Moon Paladin | [Head](../../../armour/assets/moon_paladin/head.glb) | [Body](../../../armour/assets/moon_paladin/body.glb) | [Arms](../../../armour/assets/moon_paladin/arms.glb) | [Legs](../../../armour/assets/moon_paladin/legs.glb) |

## Carry equipment

| Model | Selection |
| --- | --- |
| [Trail Sack](../../../player/trail-sack.glb) | Original backpack with its existing grab handle, pockets and lantern hook. |
| [Plummet Belt](../02_meridian_of_needles/glb/plummet_belt.glb) | Study waist rig, retained as selected. |

The Night Study armour and backpack replacements are retired; their original study files remain archived.

## Inventory

The final lineup uses the native inventory IDs and their original GLBs. Ordinary chests and resident drops draw from the six supplies or an ammunition casket. The Pilgrim lantern is issued as starting equipment. A champion can carry up to three Mercy Phials and three purses of grey salt. Dining tables provide separate food and water servings for immediate use.

| Pickup | Use in game |
| --- | --- |
| [Mercy Phial](../../../assets/mercy_phial.glb) | Switch on the blue salt light. Trigger and drink to heal and hydrate, or tip the opened phial over your chest while burning to extinguish the flames. Either use consumes the dose. |
| [Purse of grey salt](../../../assets/items/salt_purse.glb) | Trigger and bring the purse to your mouth to eat the salt. One dose restores food and clears venom. |
| [Suture spool](../../../assets/items/suture_spool.glb) | Trigger the held spool to bind one marked wound. The spool stays in your hand for further use. |
| [Armour patchwork](../../../assets/items/armour_patchwork.glb) | Touch damaged armour and trigger the patch to restore up to 40 condition. A successful repair consumes the patch. |
| [Sharpening stone](../../../assets/items/sharpening_stone.glb) | Touch a worn melee weapon and trigger the stone to restore up to 40 condition. A successful repair consumes the stone. |
| [Pilgrim lantern](../../../assets/items/pilgrim_lantern.glb) | Carry the focused watch beam in hand or on its pack hook. Hold the lit, incensed lantern in hand to follow the smoke toward the exit. |
| [Vigil incense](../../../assets/items/incense_cone.glb) | Seat the cone in the pilgrim lantern to consume it and switch the light to incense for the rest of the floor. |

### Ammunition

All five loads share the [legacy cartridge casket](../../../player/munition-casket.glb). The marking identifies the load, and the matching round appears in hand during reloading.

| Casket | Held round | Effect |
| --- | --- | --- |
| Ball cartridge casket | [View round](../../../player/round-plain.glb) | Preserves the weapon’s own damage type and power. |
| Heavy cartridge casket | [View round](../../../player/round-heavy.glb) | Increases the shot’s power. |
| Cinder cartridge casket | [View round](../../../player/round-cinder.glb) | Applies fire damage. |
| Bile cartridge casket | [View round](../../../player/round-bile.glb) | Applies poison damage. |
| Aether cartridge casket | [View round](../../../player/round-aether.glb) | Applies magic damage. |

The [native inventory definitions](../../../native/vr_inventory.hpp) and [ammunition table](../../../native/ammunition.hpp) identify these models and loads. All Night Study pickup replacements are retired.
