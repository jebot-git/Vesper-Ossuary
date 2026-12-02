# Alternate Enemy Roster 01: The Sanatorium Choir

> **Theme:** *Silent Hill* clinical ward body horror × *Bloodborne* Healing Church liturgy  
> **Grid Scale:** 2.0 m square-by-square dungeon crawler (desktop OpenXR & standalone Quest)  
> **Form Factor:** Strictly humanoid denizens with silhouette-first combat readability at 1-square (2 m) encounter distance.

---

## Concept Art Plates

| Plate | File | Subject |
| --- | --- | --- |
| Common-Scale Lineup | [lineup.png](lineup.png) | All 5 Sanatorium Choir humanoids side-by-side in a dim Vesper Ossuary infirmary corridor |
| Hero Close-Up (Skirmisher & Duelist) | [hero_duelist.png](hero_duelist.png) | Speculum Duelist & Suture-Veiled Orderly — clinical bandages, damp tissue, brass surgical blades |
| Boss Plate | [hero_boss.png](hero_boss.png) | Conjoined Choir-Matron in candlelight — hinged-rib weak point, oxblood apron, brass IV-candelabra |

![Sanatorium Choir common-scale lineup](lineup.png)

![Speculum Duelist and Suture-Veiled Orderly close-up](hero_duelist.png)

![Conjoined Choir-Matron boss concept](hero_boss.png)

---

## Faction Identity & Visual Anchors

The **Sanatorium Choir** are the surviving attendants, vocal-ward patients, and liturgical surgeons of Vesper Ossuary's quarantine wing. They treat disease as a hymn to be excised, sutured, and sung back into the bone.

- **Palette:** Oxblood liturgical cloth, tarnished brass surgical/liturgical hardware, chalky bone splints, desaturated clinical teal ward smocks, damp exposed tissue, backlit thin pleural/vocal membranes, and unblinking wet eyes.
- **Lighting & Shading (per `DESIGN.md`):** Warm flickering candlelight against cool desaturated infirmary fill. Gouraud-interpolated vertex lighting across hard brass and masonry planes, broad damp specular highlights on exposed tissue and wet eyes, warm subsurface transmission through backlit thin membranes, and emissive/high-contrast combat tells readable in 5-bit dithered PSX-style darkness.
- **Silhouette Discipline:** Every archetype carries its weight, limb cadence, and threat axis differently so a player can identify the skirmisher, ranged caster, parry-duelist, heavy brute, and boss at one square's distance even with textures hidden.

---

## Humanoid Roster Briefs (2.0 m Grid)

### 1. Suture-Veiled Orderly
- **Role:** Skirmisher (fast flanker / gap-closer)
- **Height & Grid Footprint:** `1.72 m` tall (hunched posture `~1.55 m` crown height), `0.65 m` capsule diameter on the 2 m tile.
- **Lineage (*Silent Hill* × *Bloodborne*):** Adapts the twitching, bandaged ward silhouettes of *Silent Hill 2*'s **Bubble Head Nurse** and the frenzied crouch-rush of *Bloodborne*'s **Patient / Church Servant** into a suture-blinded infirmary orderly who navigates by breathing sounds and lunges in stuttering half-steps.
- **Silhouette & Negative Space:** Low, forward-pitched torso with a stained clinical apron and a raised surgical scalpel/blade held at hip height, reading as a tense, crooked ward silhouette below eye level.
- **Body-Horror Anatomy & Materials:** Head completely wrapped in damp, tea-stained clinical gauze pulled taut with black surgical sutures across the face; wears a frayed desaturated-teal ward smock under a stiff oxblood surgical apron, with stitched forearms and pale clutching fingers.
- **Attack Tell & Weak Point:**
  - *Tell:* Head snaps 45° sideways as the sutured hood twitches and the surgical blade draws back across the apron before a rapid lunging slash.
  - *Weak Point:* Exposed sutured nape / collar seam (`Head/Neck` joint), briefly uncovered during the lunge wind-up.

### 2. Tracheotomy Cantor
- **Role:** Ranged / Sonic Volley (corridor denial & staggered chorus bursts)
- **Height & Grid Footprint:** `1.88 m` tall, narrow `0.60 m` footprint, stands rooted near the rear edge of its 2 m square.
- **Lineage (*Bloodborne* × *Silent Hill*):** Adapts the robed, chanting height of *Bloodborne*'s **Choir / Brain Trust** wardens and the clinical throat-mutilation dread of *Silent Hill*'s **Hospital Patients**, reimagined as a living surgical horn whose voice is mechanically pried open.
- **Silhouette & Negative Space:** Tall, slender liturgical cassock topped by an upturned pale head and a tarnished brass acoustic horn jutting asymmetrically from the exposed throat.
- **Body-Horror Anatomy & Materials:** Bloodstained off-white and oxblood liturgical vestments over an exposed, damp flayed neck cavity. A tarnished brass tracheal resonator horn is grafted directly into the open windpipe, framing raw damp tissue and backlit vocal membranes.
- **Attack Tell & Weak Point:**
  - *Tell:* The Cantor tilts its chin skyward and inhales audibly as the exposed throat tissue flares; three rhythmic sonic pulses fire along the grid lane from the brass tracheal horn emitter.
  - *Weak Point:* The exposed damp trachea and brass horn collar at the neck — piercing or interrupting it during the inhale collapses the volley and staggers the Cantor.

### 3. Speculum Duelist
- **Role:** Melee Guard / Counter (directional parry & riposte specialist)
- **Height & Grid Footprint:** `1.95 m` tall, poised wide fencing stance spanning `0.85 m` on the 2 m tile.
- **Lineage (*Bloodborne* × *Silent Hill*):** Adapts the aristocratic, deliberate blade work of *Bloodborne*'s **Church Doctor / Choir Hunter** crossed with *Silent Hill*'s cold surgical metal horror, turning a Healing Church fencer into an articulated ward inquisitor.
- **Silhouette & Negative Space:** Bandaged, suture-scarred duelist wielding twin tarnished brass hinged speculum-blades in both hands; the open split-leaf gaps between the blades read cleanly as sharp negative-space forks at 2 m distance.
- **Body-Horror Anatomy & Materials:** Head tightly wound in damp, blood-streaked bandages stitched across the brow so one wet, unblinking eye glares through the wrap; damp bruised shoulders and forearms emerge from a tattered oxblood surgical wrap/apron.
- **Attack Tell & Weak Point:**
  - *Tell:* Raises both hinged brass speculum-blades diagonally across the chest and snaps their twin leaves apart with a metallic chime (active directional guard); if struck on the guarded angle, the leaves clamp shut and trigger a lunging inward thrust with a clear depth-cue wind-up.
  - *Weak Point:* Exposed damp shoulder/collarbone tissue and the unguarded flank opposite its active speculum guard plane.

### 4. IV-Candelabra Warden
- **Role:** Heavy Brute (lane anchor, sweeping stagger & wax/blood hazard)
- **Height & Grid Footprint:** `2.25 m` tall (stooped shoulder line `~2.10 m`), broad `1.15 m` capsule footprint filling the center of a 2 m square.
- **Lineage (*Bloodborne* × *Silent Hill*):** Adapts the towering lantern-bearing authority of *Bloodborne*'s **Church Giant / Church Servant** and the heavy dragging iron dread of *Silent Hill*'s **Pyramid Head / Abstract Daddy**, fused into a lumbering surgical-chapel jailer.
- **Silhouette & Negative Space:** Massive hunched shoulders wrapped in chalky bone splints and a towering vertical wrought-brass IV-stand fused with a three-arm liturgical candelabra dripping tallow and swinging glass oxblood flasks.
- **Body-Horror Anatomy & Materials:** Broad, bruised exposed shoulder tissue laced with chalky bone splints and soaked clinical teal bandages; heavy oxblood rubberized apron studded with brass buckles. The weapon-pole's hanging IV tubes loop directly into brass ports in the Warden's left forearm.
- **Attack Tell & Weak Point:**
  - *Tell:* Plants its lead boot, drags the heavy brass candelabra base back in a wide horizontal arc (candles flaring bright amber against the cool ward fill), then slams or sweeps across the player's square.
  - *Weak Point:* Exposed glass oxblood reservoir flasks hanging from the IV-candelabra crossarm and the damp spliced tissue port on the left shoulder/forearm.

### 5. Conjoined Choir-Matron (Boss)
- **Role:** Boss (multi-phase choir commander with directional guard, candlelight slam, and exposed hinged-rib weak point)
- **Height & Grid Footprint:** `2.55 m` tall, commanding `1.40 m` footprint anchored across the sanctuary threshold (fits cleanly beneath a 2.8–3.0 m ossuary arch).
- **Lineage (*Bloodborne* × *Silent Hill*):** Adapts the towering, tragic clerical silhouette of *Bloodborne*'s **Vicar Amelia / Healing Church Matriarch** merged with the conjoined, clinical twin-head grotesque of *Silent Hill 4*'s **Twin Victim** and *Silent Hill*'s **Split Head / Alessa ward iconography**.
- **Silhouette & Negative Space:** Sweeping oxblood liturgical surgical apron and faded clinical teal habit rising to twin veiled heads fused at the temple beneath a single tarnished brass halo-retractor; cradles a towering brass IV-candelabra scepter in one hand and a surgical bell-censer in the other. Her split, hinged ribcage creates an unmistakable luminous vertical cavity in her torso silhouette.
- **Body-Horror Anatomy & Materials:** Two pale, damp veiled faces fused along the temporal bone, one eye on each face held wet and glistening by delicate brass hooks. Down the sternum, her chalky white ribcage is bisected and mounted on tarnished brass surgical turnbuckles so both rib-leaves swing outward like cabinet doors, revealing a damp, warmly backlit translucent pleural membrane and a pulsing choir-heart suspended in fine sutures.
- **Attack Tell & Weak Point:**
  - *Tell:* Both heads inhale in staggered harmony as the brass turnbuckles crank audibly, swinging the hinged ribs wide to unleash a resonant liturgical scream or sweeping IV-candelabra arc; between volleys, the rib-leaves clamp partially shut as bony armor.
  - *Weak Point:* The exposed, backlit pleural membrane and pulsing choir-heart inside the hinged ribcage — vulnerable during the turnbuckle-open chorus window and after parrying her IV-candelabra overhead slam.
