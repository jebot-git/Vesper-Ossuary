# Prototype 03 — Polyrhythmic Dual-Hand Conductor (`03_poly_tempo`)

## 1. Concept Overview

**Polyrhythmic Dual-Hand Conductor** splits Vesper Ossuary's combat choreography into independent, musically interlocking streams across both hands while preserving exact musical bar integrity during bullet-time and comfortable VR kinematics inside the 2.0 m dungeon corridor.

- **Beatmap (Split-Stream Polyrhythm)**: Driven by real `audio/rhythm/playlist.json` and per-track `audio/rhythm/beatmaps/*.json` charts (`energy`, `accent`, `phrase`, `phrase_start`, `rest`, and per-kit actions).
  - **Weapon Hand (Right — Quarter-Note Accents)**: Tracks even-beat kit actions from `Conductor::challenge()` (`Block`, `Counter`, `Slash`, `Stab`, `Shot`, `Intercept`, `Riposte`) plus accented quarter-note pulses.
  - **Casting Hand (Left — Half-Time & Triplet `3:2` Rune Windows)**: Rides `timedStrokes` (`rune_casting.hpp`) across 2-beat spans. Quiet/build phrases (`energy < 0.65`) present **half-time** 2-beat rune windows (`strokePhase = 0.0`); high-energy crest phrases (`energy >= 0.65`) shift into a **3:2 triplet hemiola** (`strokePhase ∈ {0, 1/3, 2/3}` across 2 beats).
  - **Flankers (Off-Beat Syncopations)**: Left and right flankers steal syncopated off-beat windows (`beat + 0.5` eighth-note upbeats or odd-beat steals) when `flankLane()` fires or when `energy + 0.55 * accent >= 0.77`.
- **Bullet Time (Elastic Rubato Dilation)**: Reloading (`ReloadGesture` / `BreechFlick`) or rune casting (`Caster::Writing` / `Aiming`) engages a continuous $C^2$ bell-curve time dilation ($1.0\times \to 0.35\times \to 1.0\times$) keyed to gesture/beat progress $u \in [0, 1]$. The active beat stretches to $\approx 2.5\times$ its nominal real-time duration while advancing musical time by **exactly 1.0 beat**, keeping bar boundaries and phrase sync intact.
- **Acrobatics (Banked Wall-Run & Corkscrew Dash)**: Odd travel beats select between **Banked Wall-Run** (sweeping along the left/right corridor wall with comfort-clamped roll $\le 28^\circ$), **Corkscrew Dash** (helical aerial cross-aisle dash with roll $\le 28^\circ$), and **Grounded Glide** (low energy, $0^\circ$ roll). Every trajectory respects corridor wall clearance ($\ge 0.12\text{ m}$), vault ceiling clearance ($y_{\text{head}} \le 2.22\text{ m} < 2.32\text{ m}$), and exact `frameChange()` hand-reframe invariance.
- **Playspace Return (Ghost-Step Collapse)**: On combat end (`ceaseCombat()`), rather than snapping `CombatMotion` to identity, the rigid offset collapses smoothly to identity over $T_{\text{return}} = 1.5\text{ s}$ while projecting a glowing floor-grid ghost of the original STAGE `clearWalkingRoom()` rectangle and anchor beacon.

---

## 2. Mathematical Specification & Curves

### 2.1 Elastic Rubato Bell Curve

Let $u \in [0, 1]$ be normalized progress through the dilated musical beat (advancing with musical time $\mathrm{d}t_{\text{music}} = r(u)\,\mathrm{d}t_{\text{real}}$, or accelerated gently toward the recovery shoulder when a reload/glyph completes early).

Using the quintic smootherstep $S(x) = x^3(10 - 15x + 6x^2)$ on $[0, 1]$, shoulder width $w = 0.14$, and nadir rate $r_{\min} = 0.35$:

$$
\alpha(u) = \begin{cases}
S(u / w) & 0 \le u < w \\
0.97 + 0.03 \sin\!\left(\pi \frac{u - w}{1 - 2w}\right) & w \le u \le 1 - w \\
S((1 - u) / w) & 1 - w < u \le 1
\end{cases}
$$

$$
r(u) = 1.0 - (1.0 - r_{\min})\,\alpha(u) \in [0.35, 1.0]
$$

- **Boundary Continuity**: $r(0) = r(1) = 1.0$, $r'(0) = r'(1) = 0$, $r(0.5) = 0.35$.
- **Real-Time Stretch Integral**:
  $$
  \frac{T_{\text{real}}}{T_{\text{beat}}} = \int_0^1 \frac{\mathrm{d}u}{r(u)} \approx 2.48\text{–}2.52\times
  $$
  At $138.5\text{ BPM}$ ($T_{\text{beat}} \approx 0.433\text{ s}$), a single dilated beat grants $\approx 1.08\text{ s}$ of real-time reload/glyph drawing while completing **exact 1.0 musical beat** (zero bar drift).
- **Audio Coupling**: Web Audio `playbackRate` tracks $r(u)$ directly; a lowpass `BiquadFilterNode` sweeps from $18\text{ kHz}$ at $r = 1.0$ down to $1.1\text{ kHz}$ at $r = 0.35$ (`cutoff = 1100 + 16900 * ((r - 0.35) / 0.65)^2`), giving a tactile underwater-rubato focus feel without pitch discontinuity.

### 2.2 Banked Wall-Run & Corkscrew Dash Kinematics

Inside a $2.0\text{ m}$ corridor ($x \in [-1.0, +1.0]\text{ m}$, floor $y = 0$, vault spring $y_{\text{ceil}} = 2.32\text{ m}$):

- **Wall Clearance**: Lateral head position is clamped to $|x| \le 1.0 - 0.12 = 0.88\text{ m}$ (nominal wall-run lane $|x| = 0.80\text{ m}$, corkscrew dash $|x| \le 0.82\text{ m}$).
- **Ceiling Clearance**: Peak vertical lift is $\Delta y_{\max} = \text{clamp}(2.22 - y_{\text{eye}}, 0, h_{\text{move}})$ with $h_{\text{wall}} = 0.34\text{ m}$ and $h_{\text{cork}} = 0.38\text{ m}$, guaranteeing $y_{\text{head}}(t) \le 2.22\text{ m} < 2.32\text{ m}$ for all player heights.
- **VR Comfort Roll Bound**:
  - **Wall-Run**: Bank roll $\phi(t) = \text{side} \cdot \phi_{\text{wall}} \cdot \sin(\pi t)$, with $\phi_{\text{wall}} = 26^\circ$ (hard-clamped $|\phi| \le 28^\circ = 0.48869\text{ rad}$).
  - **Corkscrew Dash**: Helical lateral bow $\Delta x_{\perp}(t) = \text{side} \cdot 0.22 \sin(2\pi t)$ (clamped inside corridor clearance) paired with a comfort-bounded roll wave $\phi(t) = \text{side} \cdot 24^\circ \cdot \sin(2\pi t)$, keeping $|\phi| \le 28^\circ$ at all times while conveying a crisp aerial corkscrew sensation.
- **Hand-Reframe Invariance (`frameChange()`)**:
  Each step updates `transform` ($T_k$) from previous `transform` ($T_{k-1}$) and emits:
  $$
  \Delta q = q_k \cdot q_{k-1}^{-1}, \qquad \Delta p = p_k - \Delta q \cdot p_{k-1}
  $$
  For any exploration-space hand pose $H_{\text{exp}}$, applying $\Delta$ to $T_{k-1}(H_{\text{exp}})$ yields $T_k(H_{\text{exp}})$ identically, so `WeightedWeapon::reframe()` and `Caster::reframe()` see zero false velocity from scripted motion.

### 2.3 Ghost-Step Collapse (Playspace Return)

At combat entry, `vesper::vr::clearWalkingRoom(physicalRoom, stage, anchor.p, 0.12f)` solves the exact unobstructed STAGE rectangle (`center`, `width`, `depth`). When combat ends:

- Over $T_{\text{return}} = 1.5\text{ s}$, let $\tau = \text{clamp}(t / 1.5, 0, 1)$ and $e = S(\tau)$.
- Position collapses linearly in smooth quintic space: $p(\tau) = (1 - e)\,p_{\text{start}}$.
- Orientation collapses via shortest-arc quaternion SLERP: $q(\tau) = \text{slerp}(q_{\text{start}}, I, e)$.
- The STAGE ghost floor-grid projects at full luminance during $\tau \in [0.05, 0.85]$ and dissolves softly as the player's world head converges onto `anchor.p` at $\tau = 1.0$, where $T = I$ and `map(anchor) == anchor` exactly.

---

## 3. Native C++ Integration Notes

1. **Drop-in `Conductor` Extension**: Replace the hardcoded `if (inCombat) transportRate = 1.;` in `native/rhythm_game.hpp` with `transportRate = rubato.rate(dt, inCombat)` so `Conductor::tick()`, `secondsTo()`, and `Playback::rate` automatically propagate elastic rubato to audio and timing windows.
2. **Dual-Stream Input Routing**: Right-hand weapon actions continue reading `Conductor::challenge()`; left-hand `Caster::timedStrokes` queries `PolyBeatmap::casterWindow(beat, beatPhase, energy)` for half-time or 3:2 triplet acceptance.
3. **`CombatMotion` Upgrade**: Replace `count % 4` maneuver selection in `native/rhythm_motion.hpp` with `PolyCombatMotion::selectManeuver(energy, accent)` and replace the instant `end()` reset with `ceaseCombat()` -> 1.5 s `GhostStepCollapse` while rendering the `ClearRoom` floor grid in the dungeon stage pass.
