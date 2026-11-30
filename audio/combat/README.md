# Combat sound bank

This bank gives 67 denizens their own short alert calls and 65 weapons their own tracked-swing or release cues. The little click inside a powder report, the tightening bowstring and the breath preceding an animal call carry different timing information at arm’s length. The library uses the Mecha Hack XR practice of cutting physical Foley close, layering independently recorded contacts underneath, and publishing dry mono PCM for the positional mixer. Each of the 188 WAVs is 32 kHz mono PCM16. The source ledger lists the archived recordings used for each export. [Per-cue recording ledger](cue-sources.json) Together they contain 79.92 seconds and occupy 5,114,880 decoded PCM bytes.

## Reading the exchange

| Event | Sound and placement |
| --- | --- |
| Alert and approach | Localize the short, two-part call to the resident. The eight body families announce themselves with a physical contact before the main voice. The shell closes its jaw, the swimmer displaces water, and the iron frame rattles before its lower resonance answers. Advance sounds include paired mud contacts, three shell clicks, wingbeats and cloth brushing. Advance cadence belongs to the stride timer. |
| Guard, dodge and volley tells | A scrape rising into metal invites a block. A snort and ground scuff warns of a tackle. Three ascending partials announce a volley. All start at the telegraph socket. |
| Enemy attack and counter | Trigger the release at the active frame. Sweeps move air, thrusts cut sharply, crushes land heavily, tackles churn gravel and volleys release a fluttering note. The counter can require a different defense from the ordinary attack. |
| Player stroke | Moving steel, wood, chain or leather follows the tracked weapon. A qualified stroke plays through air. A separate cue marks a confirmed hit. A pistol or rifle settles into a leather creak after the report. The crossbow has a second, lower vibration as its limbs come to rest. A relic exhales after the glass tone. Melee swings end in a short grip or fitting movement delayed by the weapon’s weight. |
| Guard, opening and counter | One high metal contact confirms a block. The body stumbles on a stagger and the three-note ascending opening sounds at the weak point. A confirmed counter adds a second, higher contact. |
| Interception and return | Two falling pitches close at the interception disk. The return at the muzzle rises. A weak-point hit at the target falls through three pitches. |
| Retreat and defeat | The retreat has two quickly receding contacts. The longer defeat phrase drops in pitch and lands on the creature’s own moving material. |

The index maps each actor or weapon ID directly to its WAV paths. Its bindings refer to the original animation manifests. An enemy event uses `enemyFx[event.fx]`, with `enemyCounterFx` overrides during a counter. Read the frame and socket from that same event. When several bolts share one launch frame, play one release at its middle socket or the centroid of that row. Later rows receive their own onset. For weapons, use `playerOn[event.on]` at the confirmed gameplay action. When `on` equals `clip_frame`, resolve `playerFrameAction[action]` and play at the event’s frame. Confirmed impact locations come from collision. [Cue index](index.json) · [Enemy events](../../combat/attacks.json) · [Weapon events](../../combat/player-weapons.json)

## Sources and rebuild

Run `python3 tools/build_combat_sfx.py` from the repository root. The build uses NumPy, FFmpeg, the 32 kHz mono PCM excerpts in `foley.npz`, and the plucked and bowed instrument recordings in `audio/foley/sources/`. To recut the archive from a Mecha Hack XR checkout, run `python3 tools/build_combat_sfx.py --import-foley /path/to/Mecha-Hack-XR` with FFmpeg available. The renderer trims field preroll, varies playback speed, layers the edited recordings, fades both ends and scales peaks by the event's role. All audible layers come from recordings. The editing and mix recipes were authored for Vesper. [Renderer](../../tools/build_combat_sfx.py)

All field recordings listed here are CC0. The archived excerpts come from Mecha Hack XR’s `art/mecha/kaiju-audio-prototype/sources`, `art/mecha/weapon-audio-prototype/recordings/reports` and `art/mecha/combat-foley`. The filenames and paths in the renderer identify each source cut.

| Archived stems | Recording credit |
| --- | --- |
| voice-0, flutter-0, closure-0 | AlanCat’s jay alarm, kalhan’s cicada wings and BorzSounds’ nutshell closure. [Jay](https://freesound.org/people/AlanCat/sounds/392405/) · [Wings](https://freesound.org/people/kalhan/sounds/482733/) · [Nutcracker](https://freesound.org/people/BorzSounds/sounds/843306/) |
| throat, snort, hiss0 | Joseph Sardin’s cat growl, horse breath and owl hiss. [Growl](https://bigsoundbank.com/growling-cat-2-s1886.html) · [Horse](https://bigsoundbank.com/breath-horse-4-s1543.html) · [Owl](https://bigsoundbank.com/barn-owl-2-s1403.html) |
| jaw0, saliva, pane0, claw0 | Sardin’s carrot fracture, mouth Foley, car window knock and oven-door scrape. [Fracture](https://bigsoundbank.com/raw-carrot-crunched-2-s1595.html) · [Mouth](https://bigsoundbank.com/mouth-open-s0720.html) · [Glass](https://bigsoundbank.com/toc-toc-on-car-window-s0618.html) · [Metal](https://bigsoundbank.com/metal-grinding-2-s0857.html) |
| gravel-1, stroke-1 | Sardin’s gravel steps and oar stroke. [Gravel](https://bigsoundbank.com/steps-on-gravels-s0510.html) · [Water](https://bigsoundbank.com/rowing-quickly-s1513.html) |
| mud-steps-01, boots-leather-jump-01, arrow-feathers-01, quiver-leather-squeeze-02, sweep-1…3, draw-1…3, hammer-1…2 | Jan Schupke (Vehicle), Tinysized SFX. [Collection](https://opengameart.org/content/fantasy-sound-effects-tinysized-sfx) |
| range-1…3, cannon-1…3 | TheGreenEyedGhost’s range report and t-man95’s festival cannon. [Range](https://freesound.org/people/TheGreenEyedGhost/sounds/707777/) · [Cannon](https://freesound.org/people/t-man95/sounds/553240/) |
| clank1, rattle1 | Brian MacIntosh, Mechanical Sounds. [Collection](https://opengameart.org/content/mechanical-sounds) |

The crossbow uses faeli83’s plucked string. The relic uses Joseph Sardin’s bowed violin. Their excerpt intervals, parent files and license links are in the [shared field recording ledger](../foley/sources/README.md).
