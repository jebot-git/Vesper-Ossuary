# Sack, boots and the first descent

The 62 mono PCM16 cues run at 32 kHz. Close sounds pair recordings of a physical action with the resonance of the object it moves. On the adventurer’s sack, the buckle clicks before the hide opens. Returning it to the shoulder reverses the order and ends on the latch. On an iron bridge, the same boot sole excites the deck after the heel lands. This follows the material layering, action-timed transients, restrained footfalls and overlapping location beds in Mecha Hack XR.

Rebuild the cues using Python 3, NumPy and FFmpeg from the Vesper repository root.

```sh
python3 tools/build_dungeon_foley.py
```

The generator reads the included lossless excerpts. Re-importing them from the sibling art archive is optional. [Render recipes](../../tools/build_dungeon_foley.py) · [Recording credits and excerpt origins](sources/README.md)

## Hand and inventory cues

| Cue IDs | Emitter and trigger | Sound |
| --- | --- | --- |
| `pack_open`, `pack_close`, `stash` | Sack handle, shoulder or receiving pocket on a successful inventory transition | Brass tongue, creaking quiver hide, brushed canvas and a muffled impact |
| `holster_draw`, `holster_seat` | Left or right hip as the weapon leaves or seats | Draw releases the catch first. Seating ends with the weight and the keeper snapping shut. |
| `armour_equip`, `inventory_full` | Equipped body slot or rejected receiving pocket | Plate slides under a strap and its buckle catches. The rejection is a blunt double knock. |
| `item_pickup`, `item_drop` | Picking hand or ground contact | Soft general-purpose handling and impact |
| `item_<key>_pickup`, `item_<key>_drop` | Hand or impact point for the named inventory prop | Glass rings, a coin skips, the register lands on its boards and a pouch absorbs its rebound. |
| `watch_on/off`, `tallow_on/off`, `salt_on/off` | Active hand on changing a lamp’s state | Watch lantern shutter, ember crackle and salt grains against glass. The general `lamp_on/off` cues use the watch shutter. |

The nine prop keys are `incense_cone`, `lancet_key`, `mercy_phial`, `mourning_coin`, `pilgrim_lantern`, `salt_purse`, `suture_spool`, `wake_register` and `wax_pass`. A drop cue marks the first floor contact. Distinct resonance and rebound intervals convey the object’s material even behind the listener.

## Body and architecture

| Cue IDs | Emitter and design trigger |
| --- | --- |
| `step_stone_1…3`, `step_iron_1…3`, `step_wood_1…3` | Advancing foot. Cycle the takes by stride and select the supporting surface. Each has a heel impact followed by a toe or grit brush. |
| `jump`, `land`, `climb` | Feet leaving the floor, first grounded contact, or a climbing hand acquiring a hold |
| `hurt`, `exert` | Chest. A sharp glottal onset separates pain from the breathier voluntary effort. |
| `gate` | Arch threshold. A drawbolt precedes the short dark hinge scrape. |
| `lift_start`, `lift_dock` | Pump cage. Accelerating ratchet teeth announce departure. Three slowing contacts resolve into the landing stop. |
| `thunder` | Sky beyond the lit window at the storm flash. The recorded take develops from distant air into the first clearly audible crack about 0.57 s into the sample. |
| `descent_complete` | Final arch on first completion. Three spaced bronze pitches rise above the room bed. |

## Eight district beds

Each bed runs for eight seconds. A 720 ms equal-power overlap joins the recorded end to the beginning. Beds peak at −13.8 dBFS before bus gain so a weapon tell or pickup has space in the mix. The room recordings supply a continuous background under localized architecture and enemy cues.

| ID | District | Audible landmark |
| --- | --- | --- |
| `district_0` | Quarantine Close | Chimney wind with high rain tapping at the oriels |
| `district_1` | Anatomical Theatre | A cooling flue contracts in a tiled interior. Two bright ticks carry along the benches. |
| `district_2` | Cinder Pumpworks | Contact-microphone boiler vibration under sharp furnace embers |
| `district_3` | Winter Conservatory | Wide-band rain on glazing and leaves pushed against the panes |
| `district_4` | Flooded Chancel | A hydrophone current beneath distinct drips from the arch |
| `district_5` | Astral Scriptorium | Dry, papery leaf brushing with two ticks from the armillary |
| `district_6` | Mourning Viaduct | Exposed wind across the parapet with a low, distant watercourse |
| `district_7` | Inverted Reliquary | Bowed-sounding structural vibration and paired, long metal resonances below the floor |

The rendered bank occupies 6,012,114 bytes. Measured RMS of the room beds ranges from 0.060 to 0.080 full scale. Each loop join falls below that bed’s RMS sample-to-sample difference. All source recordings and designed resonances are reproducible offline.
