# Alternate Enemy Roster 05: The Cistern Drowned

> *Silent Hill* bloated, shroud-bound surgical horrors × *Bloodborne* Fishing Hamlet flooded under-infirmary.

---

## Faction Theme & Visual Direction

Beneath the Vesper Ossuary's dry nave lies the flooded **Under-Infirmary Cistern**—a sunken network of brick-vaulted drainage basins, brass sluice chambers, and apothecary sumps where failed quarantine patients and sump-divers were sealed when the upper wards flooded. **The Cistern Drowned** are strictly humanoid waterlogged remnants who still drag the infirmary's salvage hardware, pressurized apothecary flasks, and burial shrouds through knee-deep black water.

### Palette & Vesper Ossuary Material Contract

Aligned with [DESIGN.md](../../../DESIGN.md) (Gouraud vertex shading, per-triangle tissue/membrane/wet-eye treatments, 5-bit PSX ordered dithering, and ≤ 5,000 triangles per enemy on a single atlas surface):

- **Waterlogged Flesh (Tissue treatment):** Pale, bruised, macerated skin with broad damp highlights, painted venous mottling, and dark lividity around bolted brass collars.
- **Backlit Membranes (Membrane treatment):** Swollen translucent pleural and abdominal sacs stretched over glass and chalky bone, using warm green-amber transmission to stay legible in dark vaulted lanes.
- **Wet Eyes (Wet-Eye treatment):** Pale, dilated human eyes glistening behind cracked diving glass or parted burial shrouds, retaining dark pupil contrast under dim lantern light.
- **Infirmary Hardware & Cloth:** Corroded desaturated-teal (verdigris) and tarnished brass diving collars, pressure valves, and rivets; frayed oxblood-stained wet shrouds; chalky bone dredging hooks; leaking green-amber glass phials.
- **Lighting Anchor:** Dim green-amber oil lanterns reflected off dark cistern water, carving crisp high-contrast silhouettes at one square's distance (2 m).

---

## Concept Art Plates

### 1. Common-Scale Lineup (2 m Grid Hierarchy)
![The Cistern Drowned — Common-Scale Lineup](lineup.png)

*Left to right: Shroud-Bound Drifter (1.68 m), Phial-Lung Spitter (1.78 m), Gaff-Hook Dredger (1.92 m), Brass-Helm Diver (2.10 m), and The Cistern Matriarch (2.75 m) staged side-by-side in a flooded Vesper Ossuary stone cistern.*

### 2. Frontline Close-Up: Gaff-Hook Dredger & Brass-Helm Diver
![Gaff-Hook Dredger & Brass-Helm Diver — Hero Duelist Study](hero_duelist.png)

*Close-range anatomical and hardware study highlighting bolted verdigris-brass diving collars, macerated damp skin, wet eyes behind cracked circular viewport glass, and chalky bone-and-iron gaff hooks.*

### 3. Boss Study: The Cistern Matriarch
![The Cistern Matriarch — Boss Concept Plate](hero_boss.png)

*Boss plate in dim green-amber cistern light, showing the tarnished brass valve-crown, suture-bound oxblood shroud, surgical dredging hooks, and the backlit translucent glass-ribbed abdomen weak point.*

---

## Roster Overview (2 m Grid Scale)

| # | Name | Combat Role | Height (2 m Grid) | Silhouette Anchor | Exposed Weak Point |
|---|---|---|---|---|---|
| 1 | **Shroud-Bound Drifter** | Skirmisher / Flanker | 1.68 m (crouched) | Hunched, straightjacket-wrapped torso with twin wrist-bound bone hooks | Split-suture throat seam beneath damp shroud |
| 2 | **Phial-Lung Spitter** | Ranged / Pressurized Volley | 1.78 m (hunched) | Distended open ribcage packed with glowing green-amber glass phials | Pressurized central glass manifold in sternum |
| 3 | **Gaff-Hook Dredger** | Melee Guard / Counter Duelist | 1.92 m (upright) | Broad corroded brass diving collar + tall curved bone-iron gaff polearm | Unprotected bruised clavicle gap under collar rim |
| 4 | **Brass-Helm Diver** | Heavy Brute / Lane Blocker | 2.10 m (hulking) | Oversized tarnished-brass bell helmet + heavy valve-weighted anchor club | Cracked circular glass viewport revealing wet eyes |
| 5 | **The Cistern Matriarch** | Boss | 2.75 m (towering) | Tarnished brass valve-crown + wide draped shroud + glowing belly lantern-cage | Translucent swollen glass-ribbed abdomen sac |

---

## Humanoid Design Briefs

### 1. Shroud-Bound Drifter *(Skirmisher / Flanker)*

- **Role & 2 m Grid Scale:** Fast flanker and pressure skirmisher. Stands **1.68 m** in its water-skimming crouch (1.76 m full stretch), occupying a narrow 0.65 m capsule footprint so it can slip into flank lanes alongside heavier denizens.
- **Lineage (*Silent Hill* × *Bloodborne*):**
  - *Silent Hill 2* **Lying Figure**: Adapts the armless, canvas-bound torso silhouette and spasmodic lunging cadence.
  - *Bloodborne* **Fishing Hamlet Villager**: Adapts the drenched, shuffling harbor-corpse posture and sudden forward rush.
  - *Vesper Ossuary Adaptation*: Bound in an oxblood-stained infirmary burial shroud stitched tightly across the ribs; its forearms are lashed forward with wet linen so twin **chalky bone hooks** protrude from the wrist bindings like surgical pincers.
- **Silhouette (Untextured Read):** Compact, pitched-forward S-curve with trailing wet shroud hems and two asymmetric hooked forks jutting ahead of the knees.
- **Body-Horror Anatomy:** Pale, water-bloated shins and neck showing dark lividity; surgical horsehair sutures pull the damp oxblood linen across its face, leaving only a glistening wet mouth-slit and bruised brow.
- **Attack Tell & Weak Point:**
  - *Tell*: Drops its shoulders into the water and snaps its bound elbows outward (2-beat wind-up), telegraphing a signed diagonal slash or a low inward lunge (depth thrust cue).
  - *Weak Point*: After a parried lunge, the tension splits the wet shroud's **sutured throat seam**, exposing pale bruised tissue for a brief counter window before it re-cinches its shoulders.

---

### 2. Phial-Lung Spitter *(Ranged — Pressurized Volley)*

- **Role & 2 m Grid Scale:** Mid-lane ranged danmaku caster. Stands **1.78 m** hunched, rooted at 1–2 squares' distance (2–4 m) where stereo projectile lanes are clearly readable.
- **Lineage (*Silent Hill* × *Bloodborne*):**
  - *Silent Hill 2* **Lying Figure (Acid Spray)** & *Silent Hill: Homecoming* **Smog**: Adapts the glowing, rib-framed thoracic sac and pressurized bile-spit rhythm.
  - *Bloodborne* **Brain Trust / Winter Lantern & Fishing Hamlet Priest**: Adapts the eerie backlit head/chest glow and rhythmic lane-control projectiles.
  - *Vesper Ossuary Adaptation*: A quarantined apothecary orderly whose split ribcage has been wedged open with corroded teal-brass clamps and packed with **leaking glass phials** plumbed directly into its distended throat via verdigris tubing.
- **Silhouette (Untextured Read):** Round-shouldered, barrel-chested hunchback with protruding dorsal brass siphon pipes and a hollowed, cage-like torso silhouette.
- **Body-Horror Anatomy:** Translucent damp membrane stretched tightly across the exposed ribs glows warmly from green-amber fluid inside the phials; bruised pale fingers clutch a hand-cranked brass pressure valve at its hip.
- **Attack Tell & Weak Point:**
  - *Tell*: Cranks the hip valve (audible hiss + rising green-amber transmission in the chest phials for 2 beats), then fires a 3-shot spatial fan: two hazardous outer bile-bolts framing one **catchable/returnable central pressurized phial** with a clear center opening.
  - *Weak Point*: While its ribs flare open between volleys to vent steam, the **central glass sternum manifold** is exposed—returning the caught projectile or firing an aimed riposte shatters the manifold for high damage.

---

### 3. Gaff-Hook Dredger *(Melee Guard / Counter Duelist)*

- **Role & 2 m Grid Scale:** Primary melee duelist and rhythm-exchange lead. Stands **1.92 m** upright with a 1.65 m bone-and-iron gaff polearm that clearly occupies the front square's guard plane.
- **Lineage (*Silent Hill* × *Bloodborne*):**
  - *Bloodborne* **Fishing Hamlet Harpoon Villager & Shark-Giant (scaled to humanoid)**: Adapts the long hooked maritime polearm, wide sweeping arcs, and deliberate guard-and-riposte spacing.
  - *Silent Hill* **Nurse / Butcher**: Adapts the clinical waterlogged pallor, bolted surgical hardware, and twitching head-tilt during wind-up.
  - *Vesper Ossuary Adaptation*: An under-infirmary sump-dredger wearing a **corroded desaturated-teal and tarnished brass diving collar** bolted directly into its bruised collarbones, draped in a heavy oxblood oilcloth smock.
- **Silhouette (Untextured Read):** Tall, lean humanoid crowned by a wide circular brass shoulder-ring, paired with the unmistakable crescent hook and barbed tine of the gaff held diagonally across its guard.
- **Body-Horror Anatomy:** Macerated pale face peeking from a wet oxblood hood; bruised, veined forearms wrapped in rotting hemp; rusted brass bolts anchoring the diving collar directly into swollen tissue.
- **Attack Tell & Weak Point:**
  - *Tell*: Rotates the gaff's hooked head to the left, right, or overhead (clear directional guard rail) for 2 beats before committing to a hooking sweep or inward pull-thrust (dodge/depth cue).
  - *Weak Point*: Breaking its polearm guard forces the heavy diving collar to tilt backward, exposing the **unarmored bruised clavicle and jugular gap** beneath the tarnished brass rim for a 2-stroke directional riposte sequence.

---

### 4. Brass-Helm Diver *(Heavy Brute)*

- **Role & 2 m Grid Scale:** Heavy lane blocker and guard-breaker. Stands **2.10 m** tall and 1.15 m wide across the shoulders, filling a 2 m corridor square with unmistakable bulk while leaving clearance beneath the 2.32 m cistern vault.
- **Lineage (*Silent Hill* × *Bloodborne*):**
  - *Bloodborne* **Church Giant / Executioner**: Adapts the slow, telegraph-heavy overhead slam and immovable corridor presence.
  - *Silent Hill* **Pyramid Head / Insane Cancer**: Adapts the oppressive, bolted metal headgear concealing human flesh and the bloated, waterlogged silhouette.
  - *Vesper Ossuary Adaptation*: A sealed cistern salvage diver whose **massive tarnished-brass bell helmet** has corroded shut, trapping rising dark water inside; bloated pale flesh bulges through torn oxblood canvas sleeves as it drags a valve-weighted iron anchor club.
- **Silhouette (Untextured Read):** Domed, cylindrical diving bell head fused directly into hunched shoulders, asymmetric oversized club arm hanging near the water, and heavy weighted boots.
- **Body-Horror Anatomy:** The circular bolted brass viewport is spiderweb-cracked, revealing a pair of **glistening pale wet eyes** peering out from dark fluid; rusty water trickles continuously from the neck gaskets down swollen, bruised forearms.
- **Attack Tell & Weak Point:**
  - *Tell*: Hauls the weighted anchor club high behind its brass dome with both hands (3-beat heavy wind-up + sloshing audio cue) for a guard-crushing overhead slam (paired dodge arrows), or swings a wide horizontal sweep (directional block rail).
  - *Weak Point*: **Cracked circular glass viewport**. During post-slam recovery, the diver leans forward with its bell helm at eye level—a direct thrust or pistol shot into the cracked glass fractures the lens, blinding the brute and exposing the wet-eye cavity to critical strikes.

---

### 5. The Cistern Matriarch *(Boss)*

- **Role & 2 m Grid Scale:** Multi-phase corridor/basin boss. Towers at **2.75 m** in flooded boss chambers (vaulted 3.4 m cistern basin), commanding the full 2 m lane with sweeping surgical dredging hooks and pressurized phial volleys.
- **Lineage (*Silent Hill* × *Bloodborne*):**
  - *Bloodborne* **Orphan of Kos / Lady Maria / Vicar Amelia (humanoid silhouette)**: Adapts the tragic, towering drenched silhouette, sweeping long-reach melee phrases, and escalating anatomical phase reveals.
  - *Silent Hill 3* **Split Worm / Missionary** & *Silent Hill 2* **Flesh Lip**: Adapts the clinical suture-bound shroud, cage-suspended translucent flesh, and visceral hospital-horror anatomy.
  - *Vesper Ossuary Adaptation*: The drowned Chief Matron of the under-infirmary, crowned with a **tarnished brass valve-crown and pressure-gauge collar** bolted into her skull and shoulders. Her tattered oxblood burial shroud is sutured wide around her midsection to display a **swollen, translucent damp membrane abdomen** braced by curved glass-and-bone ribs, illuminated from within by dim green-amber fluid.
- **Silhouette (Untextured Read):** Towering, regal-yet-grotesque hourglass-and-dome profile—spoked brass valve-crown above, flaring wet shroud mantle, luminous rounded belly cage at center mass, and long drooping arms ending in curved brass-and-bone dredging hooks.
- **Body-Horror Anatomy:** Broad damp tissue highlights along elongated bruised arms; warm green-amber subsurface transmission pulsing through the translucent abdominal membrane; wet sutures, leaking glass drainage phials, and verdigris pressure hoses coiled beneath her shroud.
- **Attack Tell & Weak Point:**
  - *Phase 1 Tell (Melee Exchange)*: Raises her twin dredging hooks in an asymmetric cross-guard before chaining a 2-beat directional slash into an inward hook-pull; after a 3-beat recovery, she unlatches her shroud clasps.
  - *Phase 2 Tell (Ranged Danmaku + Melee)*: Pressure gauges on her brass valve-crown hiss and vent green-amber mist as she parts her shroud, firing an arcing fan of bile-bolts with two catchable central glass phials.
  - *Weak Point*: **Translucent swollen glass-ribbed abdomen**. Normally shielded by her crossed dredging arms and heavy wet shroud flaps, it opens cleanly during her valve-venting recovery window and immediately after a parried hook combo—inviting either a returned projectile riposte or a deep inward blade thrust directly into the backlit membrane.

---

## Encounter Staging on the 2 m Grid

A signature Under-Infirmary Cistern encounter uses three 2 m squares along a flooded vaulted lane:

- **Viewer Square (0, 0):** Ankle-deep black water; dim green-amber lantern mounted on the left jamb casts warm backlight across the enemy lane.
- **Lead Threat Square (0, +1 — 2 m):** A **Gaff-Hook Dredger** (or **Brass-Helm Diver**) holds the center guard plane, forcing directional blocks and counters.
- **Flanker / Support Square (+1, +2 — 4 m):** A **Shroud-Bound Drifter** waits on the flank to steal musical accents on odd beats, while a **Phial-Lung Spitter** behind the lead fires catchable pressurized phials through the lane gap—creating a combined melee-parry and ranged-riposte loop aligned with Vesper Ossuary's combat contract.
