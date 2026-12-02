/**
 * Vesper Ossuary — Clear Rhythmic Sentence (Playable 3D Three.js + WebXR Prototype)
 *
 * Implements:
 * 1. Live moving & 36-frame animated Sega Saturn / PSX MD3 enemies (ward_husk,
 *    scythe_warden, theatre_butcher) with 256x256 RGB555 Bayer TGA skins.
 * 2. Uncluttered Clear Rhythmic Sentence (1 active cue at a time, converging beat
 *    ring synced to Nocte Tacita Combat + beatmap, STAGE playspace floor navigation
 *    chevron, ON-BEAT clear -> 4-hit COMBO on the SAME enemy, off-beat/dodge ->
 *    cleanly advances to NEXT enemy).
 * 3. Custom GLSL ShaderMaterial Phantom Walls locking the encounter arena and
 *    dissolving cleanly once all enemies are defeated.
 * 4. Reload Bullet-Time (R): 0.25x world slowdown, selective greyscale world vs
 *    full-color player & live animated CC0 MD3 weapon (breech_open / rearm),
 *    enemies still progress and CAN hit player, taking damage snaps time to 1.0x.
 * 5. Spellcasting Bullet-Time (F): greyscale world + progressive slowdown across
 *    4 drawn 3D runes (0.35x -> 0.18x -> 0.06x -> 0.00x COMPLETE TIME STOP),
 *    releasing fires a vivid full-color arcane bolt and resumes 1.0x.
 */

import * as THREE from '../../tools/three_rhythm/node_modules/three/build/three.module.js';
import { VRButton } from '../../tools/three_rhythm/node_modules/three/examples/jsm/webxr/VRButton.js';
import {
  RhythmWeaponRig,
  WEAPON_SETS,
  DEFAULT_SET_ID,
} from '../rhythm_choreography/shared/md3_weapons.mjs';
import {
  loadEnemyRoster,
  createEnemyInstance,
  attachDesaturateHook,
  DEFAULT_ENCOUNTER_IDS,
} from './md3_enemies.mjs';

// ---------------------------------------------------------------------------
// Constants & Tuning
// ---------------------------------------------------------------------------
const AUDIO_URL = '../../audio/rhythm/a92ed4c9-2d86-4679-a5c9-7db4556a3a1e.wav';
const BEATMAP_URL = '../../audio/rhythm/beatmaps/a92ed4c9-2d86-4679-a5c9-7db4556a3a1e.json';
const FALLBACK_BPM = 136.5;

const STAGE_HALF_EXTENT = 1.2; // 2.4 m x 2.4 m STAGE playspace
const ARENA_RADIUS = 4.6;
const MAX_HP = 100;
const MAX_AMMO = 6;
const MAX_COMBO_HITS = 4;

const RELOAD_TIME_SCALE = 0.25;
const RELOAD_DURATION_REAL_S = 2.1;
const CUE_BULLET_TIME_SCALE = 0.55;

// Progressive slowdown per completed spell rune (Rune 1..4)
const SPELL_RUNE_SCALES = [0.45, 0.35, 0.18, 0.06, 0.0];
const SPELL_RUNE_NAMES = [
  'POWER (0.35×)',
  'BINDING (0.18×)',
  'FRACTURE (0.06×)',
  'TERMINUS (0.00× STOP)',
];
const SPELL_RUNE_COLORS = [0xf5c85b, 0x48e5c2, 0xc96bff, 0x70f8ff];
const SPELL_RUNE_DAMAGE = [0, 24, 46, 72, 115];

const WEAPON_SET_OPTIONS = [
  { id: 'set_01_infirmary_relic', label: '01 · Infirmary Relic' },
  { id: 'set_02_iron_chapel', label: '02 · Iron Chapel (fallback 01)' },
  { id: 'set_03_amber_ward', label: '03 · Amber Ward (fallback 01)' },
  { id: 'set_04_ashen_choir', label: '04 · Ashen Choir (fallback 01)' },
  { id: 'set_05_plague_brass', label: '05 · Plague Brass (fallback 01)' },
  { id: 'set_06_vesper_gold', label: '06 · Vesper Gold (fallback 01)' },
];

const CUE_TYPES = ['PARRY_RAIL', 'DODGE_LANE', 'CATCH_DIAMOND'];

// ---------------------------------------------------------------------------
// Custom GLSL Phantom Walls Shader
// ---------------------------------------------------------------------------
const PHANTOM_WALL_VERT = /* glsl */ `
  varying vec2 vUv;
  varying vec3 vWorldPos;
  void main() {
    vUv = uv;
    vec4 wp = modelMatrix * vec4(position, 1.0);
    vWorldPos = wp.xyz;
    gl_Position = projectionMatrix * viewMatrix * wp;
  }
`;

const PHANTOM_WALL_FRAG = /* glsl */ `
  uniform float uTime;
  uniform float uBeatPulse;
  uniform float uDissolve;
  uniform float uDesaturate;
  uniform vec3 uPlayerPos;

  varying vec2 vUv;
  varying vec3 vWorldPos;

  float hash21(vec2 p) {
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
  }

  float noise2(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = hash21(i);
    float b = hash21(i + vec2(1.0, 0.0));
    float c = hash21(i + vec2(0.0, 1.0));
    float d = hash21(i + vec2(1.0, 1.0));
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
  }

  void main() {
    // Gothic iron-lancet pointed arches repeated along the wall
    float archCols = 16.0;
    float ax = fract(vUv.x * archCols) - 0.5;
    float ay = vUv.y;

    // Vertical iron ribs & pointed gothic lancet crown
    float rib = smoothstep(0.055, 0.015, abs(ax));
    float archY = 0.72 + sqrt(max(0.0, 0.25 - ax * ax)) * 0.42;
    float archLine = smoothstep(0.032, 0.008, abs(ay - archY));
    float transom = smoothstep(0.022, 0.006, abs(ay - 0.36));
    float lattice = max(max(rib, archLine), transom * 0.65);

    // Rising spectral mist wisps
    float n1 = noise2(vec2(vUv.x * 22.0, vUv.y * 5.0 - uTime * 0.48));
    float n2 = noise2(vec2(vUv.x * 40.0 + 3.1, vUv.y * 9.0 - uTime * 0.92));
    float mist = (n1 * 0.65 + n2 * 0.35);

    // Player proximity ripple when nearing the perimeter
    float playerDist = length(vWorldPos.xz - uPlayerPos.xz);
    float prox = smoothstep(2.6, 0.7, playerDist);
    float ripple = sin(playerDist * 14.0 - uTime * 9.0) * 0.5 + 0.5;
    float proxGlow = prox * (0.45 + 0.55 * ripple);

    // Candlelight-warm rim glow + spectral teal/oxblood ossuary palette
    float baseFade = smoothstep(1.0, 0.05, ay);
    float topFade = smoothstep(1.0, 0.80, ay);
    float flicker = 0.88 + 0.12 * sin(uTime * 11.3 + vUv.x * 25.0);

    vec3 deepSpectral = vec3(0.09, 0.17, 0.21);
    vec3 candleWarm = vec3(0.95, 0.56, 0.24);
    vec3 oxbloodRim = vec3(0.68, 0.16, 0.14);

    vec3 col = mix(deepSpectral, oxbloodRim, baseFade * 0.48 + uBeatPulse * 0.22);
    col += candleWarm * (lattice * (0.45 + 0.40 * uBeatPulse) * flicker);
    col += vec3(0.45, 0.82, 0.88) * mist * 0.28;
    col += vec3(1.0, 0.78, 0.42) * proxGlow * 0.85;

    float alpha = (0.18 + mist * 0.26 + lattice * 0.44 + proxGlow * 0.32 + uBeatPulse * 0.08) * topFade;

    // Clean encounter-clear dissolve with glowing ember seam
    float dissolveNoise = mist * 0.55 + (1.0 - ay) * 0.45;
    float cut = uDissolve * 1.15;
    if (uDissolve > 0.001) {
      float edge = smoothstep(cut - 0.10, cut, dissolveNoise);
      float ember = smoothstep(cut - 0.14, cut - 0.02, dissolveNoise) * (1.0 - edge);
      col += vec3(1.0, 0.75, 0.35) * ember * 2.2;
      alpha *= edge;
      if (alpha < 0.01) discard;
    }

    // Selective world greyscale during reload / spellcast bullet-time
    float luma = dot(col, vec3(0.299, 0.587, 0.114));
    col = mix(col, vec3(luma * 0.90), clamp(uDesaturate, 0.0, 1.0));

    gl_FragColor = vec4(col, clamp(alpha, 0.0, 0.88));
  }
`;

// ---------------------------------------------------------------------------
// Audio & Beatmap Controller
// ---------------------------------------------------------------------------
class RhythmAudioEngine {
  constructor() {
    this.ctx = null;
    this.musicBuffer = null;
    this.musicSource = null;
    this.filterNode = null;
    this.musicGain = null;
    this.sfxGain = null;

    this.beatTimes = [];
    this.musicStarted = false;
    this.songTimeS = 0;
    this.currentRate = 1.0;
    this.beatIndex = 0;
    this.beatPulse = 0;
    this.durationS = 204.0;
  }

  async loadAssets() {
    // Load beatmap JSON
    try {
      const res = await fetch(BEATMAP_URL);
      if (res.ok) {
        const data = await res.json();
        if (Array.isArray(data.notes) && data.notes.length > 0) {
          this.beatTimes = data.notes.map((n) => Number(n.time_s)).filter((t) => Number.isFinite(t));
          this.durationS = Math.max(20.0, this.beatTimes[this.beatTimes.length - 1] + 0.8);
        }
      }
    } catch (_) {
      this.beatTimes = [];
    }

    // Pre-fetch WAV arrayBuffer so start() is instant
    try {
      const res = await fetch(AUDIO_URL);
      if (res.ok) {
        this._rawAudioBuf = await res.arrayBuffer();
      }
    } catch (_) {
      this._rawAudioBuf = null;
    }
  }

  async ensureStarted() {
    if (!this.ctx) {
      const AudioCtx = window.AudioContext || window.webkitAudioContext;
      if (!AudioCtx) return;
      this.ctx = new AudioCtx();
      this.filterNode = this.ctx.createBiquadFilter();
      this.filterNode.type = 'lowpass';
      this.filterNode.frequency.value = 18000;
      this.filterNode.Q.value = 1.2;

      this.musicGain = this.ctx.createGain();
      this.musicGain.gain.value = 0.42;

      this.sfxGain = this.ctx.createGain();
      this.sfxGain.gain.value = 0.55;

      this.filterNode.connect(this.musicGain);
      this.musicGain.connect(this.ctx.destination);
      this.sfxGain.connect(this.ctx.destination);
    }

    if (this.ctx.state === 'suspended') {
      await this.ctx.resume();
    }

    if (!this.musicStarted && this._rawAudioBuf) {
      try {
        if (!this.musicBuffer) {
          const copy = this._rawAudioBuf.slice(0);
          this.musicBuffer = await this.ctx.decodeAudioData(copy);
          this.durationS = this.musicBuffer.duration || this.durationS;
        }
        this._spawnLoop();
        this.musicStarted = true;
      } catch (_) {
        // Fallback silent clock if decode fails
      }
    }
  }

  _spawnLoop() {
    if (!this.ctx || !this.musicBuffer) return;
    if (this.musicSource) {
      try { this.musicSource.stop(); } catch (_) {}
    }
    const src = this.ctx.createBufferSource();
    src.buffer = this.musicBuffer;
    src.loop = true;
    src.playbackRate.value = this.currentRate;
    src.connect(this.filterNode);
    src.start(0, this.songTimeS % this.musicBuffer.duration);
    this.musicSource = src;
  }

  update(rawDt, timeScale, bulletMode) {
    // Modulate playback rate & lowpass filter cleanly for bullet-time & time-stop
    let targetRate = 1.0;
    let targetCutoff = 18000;

    if (bulletMode === 'SPELLCAST') {
      if (timeScale <= 0.01) {
        targetRate = 0.14;
        targetCutoff = 320;
      } else {
        targetRate = 0.35 + timeScale * 0.75;
        targetCutoff = 480 + timeScale * 3400;
      }
    } else if (bulletMode === 'RELOAD') {
      targetRate = 0.58;
      targetCutoff = 760;
    } else if (timeScale < 0.9) {
      targetRate = 0.88;
      targetCutoff = 5200;
    }

    this.currentRate += (targetRate - this.currentRate) * Math.min(1, rawDt * 8.0);
    if (this.musicSource && this.ctx) {
      this.musicSource.playbackRate.setTargetAtTime(this.currentRate, this.ctx.currentTime, 0.04);
    }
    if (this.filterNode && this.ctx) {
      this.filterNode.frequency.setTargetAtTime(targetCutoff, this.ctx.currentTime, 0.05);
    }

    // Advance song clock
    this.songTimeS = (this.songTimeS + rawDt * this.currentRate) % this.durationS;

    // Beat pulse tracking
    const { phase, beatIdx } = this.getBeatInfo();
    if (beatIdx !== this.beatIndex) {
      this.beatIndex = beatIdx;
      this.beatPulse = 1.0;
    } else {
      this.beatPulse = Math.max(0, this.beatPulse - rawDt * 3.6);
    }
    return phase;
  }

  getBeatInfo() {
    if (this.beatTimes.length >= 2) {
      const t = this.songTimeS;
      let lo = 0;
      let hi = this.beatTimes.length - 1;
      while (lo < hi) {
        const mid = (lo + hi + 1) >> 1;
        if (this.beatTimes[mid] <= t) lo = mid;
        else hi = mid - 1;
      }
      const prevT = this.beatTimes[lo];
      const nextT = this.beatTimes[Math.min(this.beatTimes.length - 1, lo + 1)];
      const span = Math.max(0.22, nextT - prevT);
      const phase = Math.max(0, Math.min(0.999, (t - prevT) / span));
      const distToBeatS = Math.min(Math.abs(t - prevT), Math.abs(nextT - t));
      return { beatIdx: lo, phase, span, distToBeatS };
    }
    const beatPeriod = 60.0 / FALLBACK_BPM;
    const total = this.songTimeS / beatPeriod;
    const beatIdx = Math.floor(total);
    const phase = total - beatIdx;
    const distToBeatS = Math.min(phase, 1 - phase) * beatPeriod;
    return { beatIdx, phase, span: beatPeriod, distToBeatS };
  }

  playTone(freq, duration = 0.14, type = 'triangle', gainPeak = 0.35, slideTo = null) {
    if (!this.ctx || !this.sfxGain) return;
    const now = this.ctx.currentTime;
    const osc = this.ctx.createOscillator();
    const g = this.ctx.createGain();
    osc.type = type;
    osc.frequency.setValueAtTime(freq, now);
    if (slideTo) {
      osc.frequency.exponentialRampToValueAtTime(Math.max(20, slideTo), now + duration);
    }
    g.gain.setValueAtTime(0.001, now);
    g.gain.linearRampToValueAtTime(gainPeak, now + 0.012);
    g.gain.exponentialRampToValueAtTime(0.001, now + duration);
    osc.connect(g);
    g.connect(this.sfxGain);
    osc.start(now);
    osc.stop(now + duration + 0.02);
  }

  playParry(onBeat) {
    if (onBeat) {
      this.playTone(587.3, 0.18, 'triangle', 0.42, 880);
      this.playTone(1174.6, 0.24, 'sine', 0.25, 1318.5);
    } else {
      this.playTone(340, 0.12, 'triangle', 0.28, 260);
    }
  }

  playComboHit(step) {
    const base = 440 * Math.pow(1.189, step); // ascending minor third per combo hit
    this.playTone(base, 0.16, 'sawtooth', 0.24, base * 1.5);
    this.playTone(base * 2.0, 0.22, 'sine', 0.22);
  }

  playDodge() {
    this.playTone(220, 0.14, 'sine', 0.25, 420);
  }

  playReloadClick(done = false) {
    if (done) {
      this.playTone(620, 0.09, 'square', 0.22, 920);
      setTimeout(() => this.playTone(980, 0.12, 'triangle', 0.25, 1180), 65);
    } else {
      this.playTone(310, 0.08, 'square', 0.18, 190);
    }
  }

  playRuneDraw(runeIndex) {
    const notes = [329.63, 440.0, 554.37, 659.25];
    const f = notes[Math.min(notes.length - 1, Math.max(0, runeIndex - 1))];
    this.playTone(f, 0.28, 'sine', 0.34, f * 1.02);
    this.playTone(f * 1.5, 0.34, 'triangle', 0.18);
  }

  playSpellRelease() {
    this.playTone(880, 0.38, 'sawtooth', 0.30, 180);
    this.playTone(1320, 0.28, 'sine', 0.28, 660);
  }

  playDamage() {
    this.playTone(135, 0.26, 'sawtooth', 0.45, 48);
    this.playTone(92, 0.30, 'square', 0.28, 36);
  }

  playArenaClear() {
    [392.0, 493.88, 587.33, 783.99].forEach((f, idx) => {
      setTimeout(() => this.playTone(f, 0.55, 'triangle', 0.26), idx * 95);
    });
  }
}

// ---------------------------------------------------------------------------
// Main Arena Application
// ---------------------------------------------------------------------------
export class RhythmSentenceArena {
  constructor(dom) {
    this.dom = dom;
    this.audio = new RhythmAudioEngine();

    // Shared selective greyscale uniform (world/enemies/walls ONLY; player stays full color)
    this.worldDesatUniform = { value: 0.0 };

    // Core encounter state
    this.started = false;
    this.playerHp = MAX_HP;
    this.ammo = MAX_AMMO;
    this.timeScale = 1.0;
    this.hitStopTimer = 0.0;
    this.damageFlash = 0.0;
    this.screenShake = 0.0;

    // Bullet-time mode: 'NONE' | 'CUE' | 'RELOAD' | 'SPELLCAST'
    this.bulletMode = 'NONE';
    this.reloadElapsed = 0.0;
    this.spellRunesDrawn = 0; // 0..4

    // Clear Rhythmic Sentence state: 'APPROACH' | 'PREPARE_CUE' | 'COMBO_MODE' | 'CLEARED' | 'DEFEATED'
    this.sentenceState = 'APPROACH';
    this.stateTimer = 0.0;
    this.activeEnemyIndex = 0;
    this.cueType = 'PARRY_RAIL';
    this.cueDuration = 1.55;
    this.cueElapsed = 0.0;
    this.cueDodgeDir = 1; // +1 right, -1 left
    this.comboCount = 0;
    this.comboWindowTimer = 0.0;
    this.comboBeatSpan = 0.85;
    this.totalCombosLanded = 0;
    this.totalParries = 0;
    this.totalDodges = 0;

    // Phantom wall dissolve (0 = locked, 1 = dissolved)
    this.wallDissolve = 0.0;

    // Player playspace rig (STAGE offset + desktop look)
    this.playerOffset = new THREE.Vector3(0, 0, 0);
    this.playerTargetOffset = new THREE.Vector3(0, 0, 0);
    this.yaw = 0;
    this.pitch = -0.05;
    this.isDragging = false;
    this.lastPointerX = 0;
    this.lastPointerY = 0;
    this.keys = new Set();

    // Dynamic VFX pools
    this.enemies = [];
    this.projectiles = []; // enemy projectiles (affected by timeScale & greyscale)
    this.arcaneBolts = []; // player full-color spell bolts
    this.sparks = [];

    this._initRendererAndScene();
    this._buildOssuaryArena();
    this._buildPhantomWalls();
    this._buildPlayerRig();
    this._buildCueAndNavVisuals();
    this._buildSpellRuneGuide();
    this._bindInputs();

    this._lastNow = performance.now();
    this._worldTime = 0;
    this._rawTime = 0;
  }

  async init() {
    this._setStatus('Loading PSX MD3 enemies, CC0 weapon rig & Nocte Tacita audio…');
    await Promise.all([
      this.audio.loadAssets(),
      this._loadEnemies(),
      this.weaponRig.refresh(),
    ]);
    this._updateWeaponUI();
    this._setStatus('Ready — Press ENTER OSSUARY ARENA to begin');
    this.renderer.setAnimationLoop((now) => this._tick(now));
  }

  // -------------------------------------------------------------------------
  // Scene, Lighting & Arena
  // -------------------------------------------------------------------------
  _initRendererAndScene() {
    this.renderer = new THREE.WebGLRenderer({ antialias: true, powerPreference: 'high-performance' });
    this.renderer.setPixelRatio(Math.min(window.devicePixelRatio || 1, 2));
    this.renderer.setSize(window.innerWidth, window.innerHeight);
    this.renderer.xr.enabled = true;
    this.renderer.toneMapping = THREE.ACESFilmicToneMapping;
    this.renderer.toneMappingExposure = 1.15;

    this.dom.canvasHost.appendChild(this.renderer.domElement);

    if (this.dom.vrMount) {
      const vrBtn = VRButton.createButton(this.renderer);
      vrBtn.style.position = 'static';
      vrBtn.style.width = 'auto';
      vrBtn.style.padding = '6px 12px';
      vrBtn.style.fontSize = '12px';
      this.dom.vrMount.appendChild(vrBtn);
    }

    this.scene = new THREE.Scene();
    this.scene.background = new THREE.Color(0x090b0e);
    this.scene.fog = new THREE.FogExp2(0x0a0d12, 0.072);

    this.playerRig = new THREE.Group();
    this.scene.add(this.playerRig);

    this.camera = new THREE.PerspectiveCamera(68, window.innerWidth / window.innerHeight, 0.05, 60);
    this.camera.position.set(0, 1.62, 0);
    this.playerRig.add(this.camera);

    // Lighting: cool moonlight fill + warm ossuary candlelight
    const hemi = new THREE.HemisphereLight(0x6d8aa8, 0x2a1814, 0.95);
    this.scene.add(hemi);

    const keyLight = new THREE.DirectionalLight(0xffdcb2, 1.35);
    keyLight.position.set(2.5, 6.5, 3.0);
    this.scene.add(keyLight);

    const rimLight = new THREE.DirectionalLight(0x69b4c9, 0.85);
    rimLight.position.set(-4.0, 3.2, -4.5);
    this.scene.add(rimLight);

    this.candleLights = [];
    for (let i = 0; i < 4; i++) {
      const ang = (i / 4) * Math.PI * 2 + Math.PI * 0.25;
      const pl = new THREE.PointLight(0xff8c3a, 2.2, 9.0, 1.8);
      pl.position.set(Math.cos(ang) * 3.9, 1.65, Math.sin(ang) * 3.9);
      this.scene.add(pl);
      this.candleLights.push({ light: pl, phase: i * 1.7 });
    }

    window.addEventListener('resize', () => {
      this.camera.aspect = window.innerWidth / window.innerHeight;
      this.camera.updateProjectionMatrix();
      this.renderer.setSize(window.innerWidth, window.innerHeight);
    });
  }

  _worldMat(params) {
    const mat = new THREE.MeshStandardMaterial(params);
    return attachDesaturateHook(mat, this.worldDesatUniform);
  }

  _buildOssuaryArena() {
    const arenaGroup = new THREE.Group();
    this.scene.add(arenaGroup);

    // Flagstone floor
    const floorMat = this._worldMat({
      color: 0x262930,
      roughness: 0.92,
      metalness: 0.08,
      flatShading: true,
    });
    const floor = new THREE.Mesh(new THREE.CylinderGeometry(ARENA_RADIUS + 1.2, ARENA_RADIUS + 1.2, 0.2, 16), floorMat);
    floor.position.y = -0.1;
    arenaGroup.add(floor);

    // Radial stone inlays
    const inlayMat = this._worldMat({ color: 0x3b342d, roughness: 0.85, metalness: 0.2 });
    const ringGeo = new THREE.RingGeometry(ARENA_RADIUS - 0.14, ARENA_RADIUS + 0.06, 24);
    ringGeo.rotateX(-Math.PI / 2);
    const ringMesh = new THREE.Mesh(ringGeo, inlayMat);
    ringMesh.position.y = 0.008;
    arenaGroup.add(ringMesh);

    // STAGE playspace footprint (2.4 m x 2.4 m) — brass/teal ward border
    const stageMat = this._worldMat({
      color: 0x6ea6a8,
      emissive: 0x1c474a,
      emissiveIntensity: 0.5,
      roughness: 0.4,
    });
    const s = STAGE_HALF_EXTENT;
    const edgeThick = 0.04;
    const stageEdges = [
      [0, -s, s * 2, edgeThick],
      [0, s, s * 2, edgeThick],
      [-s, 0, edgeThick, s * 2],
      [s, 0, edgeThick, s * 2],
    ];
    for (const [x, z, w, d] of stageEdges) {
      const m = new THREE.Mesh(new THREE.BoxGeometry(w, 0.015, d), stageMat);
      m.position.set(x, 0.008, z);
      arenaGroup.add(m);
    }

    // 8 Gothic stone columns & candlelight braziers around perimeter
    const stoneMat = this._worldMat({ color: 0x34363d, roughness: 0.9, flatShading: true });
    const brassMat = this._worldMat({ color: 0x9b7a44, roughness: 0.45, metalness: 0.65 });
    const flameMat = attachDesaturateHook(
      new THREE.MeshBasicMaterial({ color: 0xffa84c }),
      this.worldDesatUniform
    );

    this.brazierFlames = [];
    for (let i = 0; i < 8; i++) {
      const ang = (i / 8) * Math.PI * 2;
      const r = ARENA_RADIUS + 0.25;
      const col = new THREE.Mesh(new THREE.CylinderGeometry(0.22, 0.28, 4.4, 6), stoneMat);
      col.position.set(Math.cos(ang) * r, 2.2, Math.sin(ang) * r);
      arenaGroup.add(col);

      const bowl = new THREE.Mesh(new THREE.CylinderGeometry(0.24, 0.14, 0.22, 6), brassMat);
      bowl.position.set(Math.cos(ang) * (r - 0.55), 1.35, Math.sin(ang) * (r - 0.55));
      arenaGroup.add(bowl);

      const flame = new THREE.Mesh(new THREE.OctahedronGeometry(0.13, 0), flameMat);
      flame.position.set(bowl.position.x, 1.56, bowl.position.z);
      arenaGroup.add(flame);
      this.brazierFlames.push({ mesh: flame, baseY: 1.56, phase: i * 1.1 });
    }

    // Floating dust motes (slow down with timeScale, completely FREEZE at 0.00x!)
    const moteCount = 140;
    const motePos = new Float32Array(moteCount * 3);
    this.moteSeeds = new Float32Array(moteCount * 3);
    for (let i = 0; i < moteCount; i++) {
      const a = Math.random() * Math.PI * 2;
      const rad = 0.6 + Math.random() * (ARENA_RADIUS - 0.4);
      motePos[i * 3] = Math.cos(a) * rad;
      motePos[i * 3 + 1] = 0.3 + Math.random() * 3.2;
      motePos[i * 3 + 2] = Math.sin(a) * rad;
      this.moteSeeds[i * 3] = Math.random() * Math.PI * 2;
      this.moteSeeds[i * 3 + 1] = 0.12 + Math.random() * 0.22;
      this.moteSeeds[i * 3 + 2] = (Math.random() - 0.5) * 0.18;
    }
    const moteGeo = new THREE.BufferGeometry();
    moteGeo.setAttribute('position', new THREE.BufferAttribute(motePos, 3));
    const moteMat = attachDesaturateHook(
      new THREE.PointsMaterial({
        color: 0xf4cfa0,
        size: 0.045,
        transparent: true,
        opacity: 0.65,
        depthWrite: false,
      }),
      this.worldDesatUniform
    );
    this.dustMotes = new THREE.Points(moteGeo, moteMat);
    arenaGroup.add(this.dustMotes);
  }

  _buildPhantomWalls() {
    this.phantomWallUniforms = {
      uTime: { value: 0 },
      uBeatPulse: { value: 0 },
      uDissolve: { value: 0 },
      uDesaturate: this.worldDesatUniform,
      uPlayerPos: { value: new THREE.Vector3() },
    };

    const wallMat = new THREE.ShaderMaterial({
      vertexShader: PHANTOM_WALL_VERT,
      fragmentShader: PHANTOM_WALL_FRAG,
      uniforms: this.phantomWallUniforms,
      transparent: true,
      depthWrite: false,
      side: THREE.DoubleSide,
      blending: THREE.AdditiveBlending,
    });

    const wallGeo = new THREE.CylinderGeometry(ARENA_RADIUS, ARENA_RADIUS, 3.6, 32, 1, true);
    this.phantomWallsMesh = new THREE.Mesh(wallGeo, wallMat);
    this.phantomWallsMesh.position.y = 1.8;
    this.scene.add(this.phantomWallsMesh);
  }

  // -------------------------------------------------------------------------
  // Player Hands & Live CC0 MD3 Weapon Rig (ALWAYS FULL COLOR!)
  // -------------------------------------------------------------------------
  _buildPlayerRig() {
    // Desktop view-attached hands (swapped cleanly to WebXR controllers when in XR)
    this.desktopHands = new THREE.Group();
    this.camera.add(this.desktopHands);

    // Gauntlet materials — intentionally NOT hooked to worldDesatUniform!
    const gloveMat = new THREE.MeshStandardMaterial({
      color: 0x6b2226, // rich oxblood leather
      roughness: 0.55,
      metalness: 0.25,
    });
    const cuffMat = new THREE.MeshStandardMaterial({
      color: 0xc99c4c, // tarnished brass cuff
      roughness: 0.35,
      metalness: 0.72,
    });

    const makeHandVisual = () => {
      const g = new THREE.Group();
      const palm = new THREE.Mesh(new THREE.BoxGeometry(0.085, 0.065, 0.13), gloveMat);
      const cuff = new THREE.Mesh(new THREE.BoxGeometry(0.098, 0.078, 0.055), cuffMat);
      cuff.position.z = 0.075;
      g.add(palm, cuff);
      return g;
    };

    this.rightHandMount = new THREE.Group();
    this.rightHandMount.position.set(0.28, -0.24, -0.44);
    this.rightHandMount.add(makeHandVisual());
    this.desktopHands.add(this.rightHandMount);

    this.leftHandMount = new THREE.Group();
    this.leftHandMount.position.set(-0.28, -0.25, -0.42);
    this.leftHandMount.add(makeHandVisual());
    this.desktopHands.add(this.leftHandMount);

    // Fallback weapon mesh if MD3 fetch fails
    const fallbackSword = new THREE.Mesh(
      new THREE.BoxGeometry(0.04, 0.04, 0.55),
      new THREE.MeshStandardMaterial({ color: 0xd9a84e, metalness: 0.7, roughness: 0.3 })
    );
    fallbackSword.position.z = -0.28;

    this.weaponMount = new THREE.Group();
    this.weaponMount.add(fallbackSword);
    this.rightHandMount.add(this.weaponMount);

    this.weaponRig = new RhythmWeaponRig(this.weaponMount, {
      fallbackObject: fallbackSword,
      initialSetId: DEFAULT_SET_ID,
      initialClass: 'pistol', // Start with revolver so R immediately drives breech_open cylinder!
      scale: 1.05,
      onChange: () => this._updateWeaponUI(),
    });

    // WebXR controllers
    this.xrLeft = this.renderer.xr.getController(0);
    this.xrRight = this.renderer.xr.getController(1);
    this.playerRig.add(this.xrLeft, this.xrRight);

    this.xrRight.addEventListener('selectstart', () => this.triggerPrimaryAction());
    this.xrRight.addEventListener('squeezestart', () => this.startReload());
    this.xrLeft.addEventListener('selectstart', () => {
      if (this.bulletMode === 'SPELLCAST') this.advanceSpellRune();
      else this.toggleSpellcast();
    });
    this.xrLeft.addEventListener('squeezestart', () => this.toggleSpellcast());

    this.renderer.xr.addEventListener('sessionstart', () => {
      this.desktopHands.visible = false;
      this.xrRight.add(this.weaponMount);
      this.xrLeft.add(this.runeGuideGroup);
      this.runeGuideGroup.position.set(0, 0.14, -0.26);
    });
    this.renderer.xr.addEventListener('sessionend', () => {
      this.desktopHands.visible = true;
      this.rightHandMount.add(this.weaponMount);
      this.leftHandMount.add(this.runeGuideGroup);
      this.runeGuideGroup.position.set(0.18, 0.16, -0.22);
    });
  }

  // -------------------------------------------------------------------------
  // Active Rhythm Cue & Floor Playspace Navigation Chevron
  // -------------------------------------------------------------------------
  _buildCueAndNavVisuals() {
    // 1) Floor STAGE playspace navigation chevron + compass ribbon (points toward active cue!)
    this.navGroup = new THREE.Group();
    this.navGroup.position.y = 0.03;
    this.scene.add(this.navGroup);

    const navMat = new THREE.MeshBasicMaterial({
      color: 0x4ef0d0,
      transparent: true,
      opacity: 0.85,
      side: THREE.DoubleSide,
    });
    const ribbonGeo = new THREE.PlaneGeometry(0.16, 0.95);
    ribbonGeo.rotateX(-Math.PI / 2);
    ribbonGeo.translate(0, 0, -0.58);
    this.navRibbon = new THREE.Mesh(ribbonGeo, navMat);
    this.navGroup.add(this.navRibbon);

    // Bold forward chevron arrow
    const chevShape = new THREE.Shape();
    chevShape.moveTo(0, 0.32);
    chevShape.lineTo(0.24, 0.0);
    chevShape.lineTo(0.12, 0.0);
    chevShape.lineTo(0, 0.16);
    chevShape.lineTo(-0.12, 0.0);
    chevShape.lineTo(-0.24, 0.0);
    chevShape.closePath();
    const chevGeo = new THREE.ShapeGeometry(chevShape);
    chevGeo.rotateX(-Math.PI / 2);
    chevGeo.translate(0, 0.005, -1.02);
    this.navChevron = new THREE.Mesh(
      chevGeo,
      new THREE.MeshBasicMaterial({ color: 0xf7d06b, transparent: true, opacity: 0.95, side: THREE.DoubleSide })
    );
    this.navGroup.add(this.navChevron);

    // 2) Single Unambiguous Spatial Cue Group (1 active cue at a time)
    this.cueGroup = new THREE.Group();
    this.cueGroup.visible = false;
    this.scene.add(this.cueGroup);

    // Target beat ring (fixed size)
    this.cueTargetRing = new THREE.Mesh(
      new THREE.RingGeometry(0.24, 0.285, 32),
      new THREE.MeshBasicMaterial({ color: 0xf6c95e, transparent: true, opacity: 0.92, side: THREE.DoubleSide })
    );
    this.cueGroup.add(this.cueTargetRing);

    // Converging beat ring (shrinks smoothly onto target ring on the beat!)
    this.cueApproachRing = new THREE.Mesh(
      new THREE.RingGeometry(0.255, 0.285, 32),
      new THREE.MeshBasicMaterial({ color: 0xffffff, transparent: true, opacity: 0.9, side: THREE.DoubleSide })
    );
    this.cueGroup.add(this.cueApproachRing);

    // Parry / Cut Rail bar
    this.cueParryRail = new THREE.Mesh(
      new THREE.BoxGeometry(0.76, 0.055, 0.03),
      new THREE.MeshBasicMaterial({ color: 0xff5a4a, transparent: true, opacity: 0.95 })
    );
    this.cueParryRail.rotation.z = Math.PI * 0.22;
    this.cueGroup.add(this.cueParryRail);

    // Dodge Lane chevron arrow
    this.cueDodgeArrow = new THREE.Mesh(
      new THREE.ConeGeometry(0.18, 0.42, 4),
      new THREE.MeshBasicMaterial({ color: 0x45f0cf, transparent: true, opacity: 0.95 })
    );
    this.cueDodgeArrow.rotation.z = -Math.PI / 2;
    this.cueGroup.add(this.cueDodgeArrow);

    // Catch / Intercept diamond
    this.cueCatchDiamond = new THREE.Mesh(
      new THREE.OctahedronGeometry(0.18, 0),
      new THREE.MeshBasicMaterial({ color: 0x72e6ff, wireframe: false, transparent: true, opacity: 0.9 })
    );
    this.cueGroup.add(this.cueCatchDiamond);
  }

  // -------------------------------------------------------------------------
  // 3D Floating Spellcasting Rune Guide (ALWAYS FULL COLOR!)
  // -------------------------------------------------------------------------
  _buildSpellRuneGuide() {
    this.runeGuideGroup = new THREE.Group();
    this.runeGuideGroup.position.set(0.18, 0.16, -0.22);
    this.runeGuideGroup.visible = false;
    this.leftHandMount.add(this.runeGuideGroup);

    // Outer arcane circle
    const outerCircle = new THREE.Mesh(
      new THREE.RingGeometry(0.20, 0.218, 36),
      new THREE.MeshBasicMaterial({ color: 0xd99cff, transparent: true, opacity: 0.85, side: THREE.DoubleSide })
    );
    this.runeGuideGroup.add(outerCircle);

    // 4 glowing 3D rune nodes arranged in a diamond
    const positions = [
      [0, 0.13, 0.01],    // Rune 1: Power (top)
      [0.13, 0, 0.01],    // Rune 2: Binding (right)
      [0, -0.13, 0.01],   // Rune 3: Fracture (bottom)
      [-0.13, 0, 0.01],   // Rune 4: Terminus (left)
    ];

    this.runeNodes = positions.map(([x, y, z], idx) => {
      const mat = new THREE.MeshBasicMaterial({
        color: SPELL_RUNE_COLORS[idx],
        transparent: true,
        opacity: 0.35,
      });
      const mesh = new THREE.Mesh(new THREE.OctahedronGeometry(0.036, 0), mat);
      mesh.position.set(x, y, z);
      this.runeGuideGroup.add(mesh);
      return { mesh, mat, baseColor: SPELL_RUNE_COLORS[idx] };
    });

    // Connecting glowing rune stroke line (revealed progressively 1->4)
    const strokePts = [
      new THREE.Vector3(0, 0.13, 0.015),
      new THREE.Vector3(0.13, 0, 0.015),
      new THREE.Vector3(0, -0.13, 0.015),
      new THREE.Vector3(-0.13, 0, 0.015),
      new THREE.Vector3(0, 0.13, 0.015),
    ];
    this.runeStrokeGeo = new THREE.BufferGeometry().setFromPoints(strokePts);
    this.runeStrokeGeo.setDrawRange(0, 0);
    this.runeStrokeLine = new THREE.Line(
      this.runeStrokeGeo,
      new THREE.LineBasicMaterial({ color: 0x80ffff, linewidth: 2 })
    );
    this.runeGuideGroup.add(this.runeStrokeLine);
  }

  // -------------------------------------------------------------------------
  // Load Real Animated PSX MD3 Enemies
  // -------------------------------------------------------------------------
  async _loadEnemies() {
    const roster = await loadEnemyRoster();
    const orbitAngles = [-0.62, 0.0, 0.62];
    const orbitRadii = [2.65, 2.45, 2.75];

    for (let i = 0; i < DEFAULT_ENCOUNTER_IDS.length; i++) {
      const id = DEFAULT_ENCOUNTER_IDS[i];
      const entry = roster.byId.get(id) || roster.enemies[i];
      if (!entry) continue;

      const inst = await createEnemyInstance(entry, {
        desaturateUniform: this.worldDesatUniform,
      });

      // Diegetic HP bar above enemy head
      const hpBg = new THREE.Mesh(
        new THREE.PlaneGeometry(0.68, 0.065),
        attachDesaturateHook(
          new THREE.MeshBasicMaterial({ color: 0x1a1414, side: THREE.DoubleSide }),
          this.worldDesatUniform
        )
      );
      const hpFill = new THREE.Mesh(
        new THREE.PlaneGeometry(0.64, 0.042),
        attachDesaturateHook(
          new THREE.MeshBasicMaterial({ color: 0xd93838, side: THREE.DoubleSide }),
          this.worldDesatUniform
        )
      );
      hpFill.position.z = 0.004;
      const hpGroup = new THREE.Group();
      hpGroup.add(hpBg, hpFill);
      hpGroup.position.set(0, (entry.target_height_m || 1.85) + 0.25, 0);
      inst.root.add(hpGroup);

      this.scene.add(inst.root);

      const angle = orbitAngles[i];
      const radius = orbitRadii[i];
      const enemyState = {
        index: i,
        id: entry.id,
        name: entry.name,
        inst,
        hpGroup,
        hpFill,
        maxHp: 100,
        hp: 100,
        alive: true,
        angle,
        baseRadius: radius,
        currentRadius: radius,
        strafeDir: i % 2 === 0 ? 1 : -1,
        strafeSpeed: 0.38 + i * 0.09,
        animState: 'idle', // 'idle' | 'tell_strike' | 'stagger' | 'dead'
        animTime: i * 0.4,
        hitFlash: 0,
        deathDrop: 0,
      };
      this._placeEnemyAtPolar(enemyState);
      this.enemies.push(enemyState);
    }
  }

  _placeEnemyAtPolar(e) {
    // Angle 0 is directly in front of the player (-Z)
    const x = Math.sin(e.angle) * e.currentRadius;
    const z = -Math.cos(e.angle) * e.currentRadius;
    e.inst.root.position.set(x, -e.deathDrop, z);
    e.inst.root.lookAt(this.playerOffset.x, -e.deathDrop, this.playerOffset.z);
  }

  // -------------------------------------------------------------------------
  // Controls & Event Binding
  // -------------------------------------------------------------------------
  _bindInputs() {
    window.addEventListener('keydown', (ev) => {
      if (ev.repeat) return;
      const code = ev.code;
      this.keys.add(code);

      if (!this.started && (code === 'Space' || code === 'Enter')) {
        this.beginEncounter();
        return;
      }

      if (code === 'Space') {
        ev.preventDefault();
        this.triggerPrimaryAction();
      } else if (code === 'KeyR') {
        this.startReload();
      } else if (code === 'KeyF') {
        this.toggleSpellcast();
      } else if (code === 'KeyA' || code === 'ArrowLeft') {
        this.triggerDodge(-1);
      } else if (code === 'KeyD' || code === 'ArrowRight') {
        this.triggerDodge(1);
      } else if (code === 'Digit1' || code === 'Digit2' || code === 'Digit3' || code === 'Digit4') {
        const num = Number(code.slice(5));
        if (this.bulletMode === 'SPELLCAST') {
          this.drawSpecificRune(num);
        } else {
          const classes = ['pistol', 'rifle', 'sword', 'polearm'];
          this.weaponRig.setWeaponClass(classes[num - 1]);
        }
      } else if (code === 'KeyQ') {
        const order = ['pistol', 'rifle', 'sword', 'polearm'];
        const next = order[(order.indexOf(this.weaponRig.weaponClass) + 1) % order.length];
        this.weaponRig.setWeaponClass(next);
      } else if (code === 'KeyV') {
        this.weaponRig.cycleVariant(1);
      } else if (code === 'KeyX') {
        this.resetEncounter();
      }
    });

    window.addEventListener('keyup', (ev) => {
      this.keys.delete(ev.code);
    });

    const canvas = this.renderer.domElement;
    canvas.addEventListener('pointerdown', (ev) => {
      if (!this.started) return;
      if (ev.button === 0) {
        this.isDragging = true;
        this.lastPointerX = ev.clientX;
        this.lastPointerY = ev.clientY;
        this._pointerDownTime = performance.now();
        this._pointerMoved = 0;
      }
    });

    window.addEventListener('pointermove', (ev) => {
      if (!this.isDragging) return;
      const dx = ev.clientX - this.lastPointerX;
      const dy = ev.clientY - this.lastPointerY;
      this.lastPointerX = ev.clientX;
      this.lastPointerY = ev.clientY;
      this._pointerMoved += Math.abs(dx) + Math.abs(dy);
      this.yaw -= dx * 0.0045;
      this.pitch = Math.max(-0.55, Math.min(0.45, this.pitch - dy * 0.0035));
    });

    window.addEventListener('pointerup', () => {
      if (!this.isDragging) return;
      this.isDragging = false;
      if (this._pointerMoved < 10 && performance.now() - this._pointerDownTime < 280) {
        this.triggerPrimaryAction();
      }
    });

    // HUD buttons
    if (this.dom.startBtn) {
      this.dom.startBtn.addEventListener('click', () => this.beginEncounter());
    }
    if (this.dom.resetBtn) {
      this.dom.resetBtn.addEventListener('click', () => this.resetEncounter());
    }
    if (this.dom.setSelect) {
      this.dom.setSelect.innerHTML = '';
      for (const s of WEAPON_SET_OPTIONS) {
        const opt = document.createElement('option');
        opt.value = s.id;
        opt.textContent = s.label;
        this.dom.setSelect.appendChild(opt);
      }
      this.dom.setSelect.addEventListener('change', () => {
        const chosen = this.dom.setSelect.value;
        const valid = WEAPON_SETS.some((w) => w.id === chosen) ? chosen : DEFAULT_SET_ID;
        this.weaponRig.setWeaponSet(valid);
      });
    }
    if (this.dom.classButtons) {
      for (const btn of this.dom.classButtons) {
        btn.addEventListener('click', () => {
          this.weaponRig.setWeaponClass(btn.dataset.weaponClass);
        });
      }
    }
  }

  // -------------------------------------------------------------------------
  // Encounter Lifecycle
  // -------------------------------------------------------------------------
  async beginEncounter() {
    await this.audio.ensureStarted();
    this.started = true;
    if (this.dom.startOverlay) this.dom.startOverlay.style.display = 'none';
    this.resetEncounter();
  }

  resetEncounter() {
    this.playerHp = MAX_HP;
    this.ammo = MAX_AMMO;
    this.timeScale = 1.0;
    this.bulletMode = 'NONE';
    this.worldDesatUniform.value = 0.0;
    this.reloadElapsed = 0;
    this.spellRunesDrawn = 0;
    this.runeGuideGroup.visible = false;
    this.hitStopTimer = 0;
    this.damageFlash = 0;
    this.wallDissolve = 0;
    this.comboCount = 0;
    this.totalCombosLanded = 0;
    this.totalParries = 0;
    this.totalDodges = 0;
    this.playerOffset.set(0, 0, 0);
    this.playerTargetOffset.set(0, 0, 0);

    // Clear active projectiles
    for (const p of this.projectiles) this.scene.remove(p.mesh);
    this.projectiles.length = 0;
    for (const b of this.arcaneBolts) this.scene.remove(b.mesh);
    this.arcaneBolts.length = 0;

    // Reset all 3 enemies
    const orbitAngles = [-0.62, 0.0, 0.62];
    const orbitRadii = [2.65, 2.45, 2.75];
    this.enemies.forEach((e, idx) => {
      e.hp = e.maxHp;
      e.alive = true;
      e.angle = orbitAngles[idx % orbitAngles.length];
      e.currentRadius = orbitRadii[idx % orbitRadii.length];
      e.animState = 'idle';
      e.animTime = idx * 0.35;
      e.hitFlash = 0;
      e.deathDrop = 0;
      e.inst.root.visible = true;
      e.inst.setEmissive(0x000000, 0);
      e.hpFill.scale.x = 1.0;
      this._placeEnemyAtPolar(e);
    });

    this.activeEnemyIndex = 0;
    this.sentenceState = 'APPROACH';
    this.stateTimer = 0.75;
    this.cueGroup.visible = false;
  }

  _livingEnemies() {
    return this.enemies.filter((e) => e.alive);
  }

  _advanceToNextEnemy() {
    this.comboCount = 0;
    this.cueGroup.visible = false;
    const living = this._livingEnemies();
    if (living.length === 0) {
      this.sentenceState = 'CLEARED';
      this.bulletMode = 'NONE';
      this.runeGuideGroup.visible = false;
      this.audio.playArenaClear();
      return;
    }

    // Advance index strictly to next living enemy
    for (let step = 1; step <= this.enemies.length; step++) {
      const cand = (this.activeEnemyIndex + step) % this.enemies.length;
      if (this.enemies[cand].alive) {
        this.activeEnemyIndex = cand;
        break;
      }
    }
    this.sentenceState = 'APPROACH';
    this.stateTimer = 0.85;
  }

  // -------------------------------------------------------------------------
  // Player Actions: Clear Cue / Combo / Dodge / Reload / Spellcast
  // -------------------------------------------------------------------------
  triggerPrimaryAction() {
    if (!this.started || this.sentenceState === 'CLEARED' || this.sentenceState === 'DEFEATED') return;
    this.audio.ensureStarted();

    // If spellcasting, clicking/Space traces the next rune (or releases at Rune 4!)
    if (this.bulletMode === 'SPELLCAST') {
      if (this.spellRunesDrawn < 4) {
        this.advanceSpellRune();
      } else {
        this.releaseSpell();
      }
      return;
    }

    // If reloading, ignore fire until reload finishes
    if (this.bulletMode === 'RELOAD') return;

    this.weaponRig.triggerFire();
    if (this.weaponRig.weaponClass === 'pistol' || this.weaponRig.weaponClass === 'rifle') {
      this.ammo = Math.max(0, this.ammo - 1);
    }

    const active = this.enemies[this.activeEnemyIndex];
    if (!active || !active.alive) return;

    // 1) Clearing active enemy attack cue
    if (this.sentenceState === 'PREPARE_CUE') {
      const progress = this.cueElapsed / this.cueDuration;
      // On-beat window: when converging beat ring is near target (0.62..0.95) or synced beat is close
      const beatInfo = this.audio.getBeatInfo();
      const ringAligned = progress >= 0.58 && progress <= 0.96;
      const beatAligned = beatInfo.distToBeatS <= 0.145;
      const isOnBeat = ringAligned && (beatAligned || (progress >= 0.72 && progress <= 0.90));

      // Clear any enemy catch projectile
      for (let i = this.projectiles.length - 1; i >= 0; i--) {
        this.scene.remove(this.projectiles[i].mesh);
        this.projectiles.splice(i, 1);
      }

      if (isOnBeat) {
        // ON-BEAT CLEAR -> Enter COMBO MODE on the SAME enemy!
        this.totalParries++;
        this.audio.playParry(true);
        this.sentenceState = 'COMBO_MODE';
        this.comboCount = 1;
        this.comboWindowTimer = this.comboBeatSpan;
        this.hitStopTimer = 0.065;
        this._damageEnemy(active, 20, true);
        active.animState = 'stagger';
        active.animTime = 0;
        this._spawnSparks(active.inst.getTagWorld('tag_weakpoint'), 0xf6c95e, 14);
      } else {
        // NORMAL (OFF-BEAT) CLEAR -> Clean defense, 0 combo, advance to NEXT enemy!
        this.totalParries++;
        this.audio.playParry(false);
        this._damageEnemy(active, 8, false);
        active.animState = 'idle';
        this._spawnSparks(active.inst.getTagWorld('tag_weapon'), 0x99d6e0, 8);
        this._advanceToNextEnemy();
      }
      return;
    }

    // 2) Chaining follow-up hits in COMBO MODE on the SAME enemy
    if (this.sentenceState === 'COMBO_MODE') {
      this.comboCount++;
      this.totalCombosLanded++;
      this.audio.playComboHit(this.comboCount);
      this.hitStopTimer = 0.065;
      this.comboWindowTimer = this.comboBeatSpan;
      active.animState = 'stagger';
      active.animTime = 0.12;
      const dmg = 16 + this.comboCount * 5;
      this._damageEnemy(active, dmg, true);
      this._spawnSparks(active.inst.getTagWorld('tag_weakpoint'), 0xffb347, 16);

      if (!active.alive || this.comboCount >= MAX_COMBO_HITS) {
        this._advanceToNextEnemy();
      }
      return;
    }
  }

  triggerDodge(dir) {
    if (!this.started || this.sentenceState === 'CLEARED' || this.sentenceState === 'DEFEATED') return;
    // Clamp lateral sidestep inside the 2.4 m STAGE playspace
    this.playerTargetOffset.x = THREE.MathUtils.clamp(
      this.playerTargetOffset.x + dir * 0.58,
      -STAGE_HALF_EXTENT + 0.25,
      STAGE_HALF_EXTENT - 0.25
    );
    this.audio.playDodge();

    // Dodging during PREPARE_CUE cleanly resolves the defense and advances to NEXT enemy!
    if (this.sentenceState === 'PREPARE_CUE') {
      this.totalDodges++;
      for (let i = this.projectiles.length - 1; i >= 0; i--) {
        this.scene.remove(this.projectiles[i].mesh);
        this.projectiles.splice(i, 1);
      }
      const active = this.enemies[this.activeEnemyIndex];
      if (active) active.animState = 'idle';
      this._advanceToNextEnemy();
    }
  }

  startReload() {
    if (!this.started || this.sentenceState === 'CLEARED' || this.sentenceState === 'DEFEATED') return;
    if (this.bulletMode === 'RELOAD') return;
    this.audio.ensureStarted();

    // Exit spellcast if active
    this.runeGuideGroup.visible = false;
    this.spellRunesDrawn = 0;

    this.bulletMode = 'RELOAD';
    this.reloadElapsed = 0.0;
    this.weaponRig.triggerRearm();
    this.audio.playReloadClick(false);
  }

  toggleSpellcast() {
    if (!this.started || this.sentenceState === 'CLEARED' || this.sentenceState === 'DEFEATED') return;
    this.audio.ensureStarted();

    if (this.bulletMode === 'SPELLCAST') {
      if (this.spellRunesDrawn > 0) {
        this.releaseSpell();
      } else {
        // Cancel spellcast cleanly
        this.bulletMode = 'NONE';
        this.runeGuideGroup.visible = false;
      }
      return;
    }

    // Enter Spellcasting Bullet-Time (greyscale world, full-color player & runes)
    this.bulletMode = 'SPELLCAST';
    this.spellRunesDrawn = 0;
    this.runeGuideGroup.visible = true;
    this._refreshRuneVisuals();
    this.audio.playTone(261.6, 0.22, 'sine', 0.24, 329.6);
  }

  advanceSpellRune() {
    if (this.bulletMode !== 'SPELLCAST') return;
    if (this.spellRunesDrawn >= 4) {
      this.releaseSpell();
      return;
    }
    this.spellRunesDrawn++;
    this._refreshRuneVisuals();
    this.audio.playRuneDraw(this.spellRunesDrawn);
  }

  drawSpecificRune(runeNum) {
    if (this.bulletMode !== 'SPELLCAST') return;
    if (runeNum === this.spellRunesDrawn + 1 || runeNum > this.spellRunesDrawn) {
      this.spellRunesDrawn = Math.min(4, runeNum);
      this._refreshRuneVisuals();
      this.audio.playRuneDraw(this.spellRunesDrawn);
    }
  }

  _refreshRuneVisuals() {
    this.runeNodes.forEach((n, idx) => {
      const done = idx < this.spellRunesDrawn;
      const next = idx === this.spellRunesDrawn;
      n.mat.opacity = done ? 1.0 : (next ? 0.72 : 0.22);
      n.mesh.scale.setScalar(done ? 1.45 : (next ? 1.15 : 0.8));
    });
    const count = this.spellRunesDrawn >= 4 ? 5 : Math.max(0, this.spellRunesDrawn);
    this.runeStrokeGeo.setDrawRange(0, count);
  }

  releaseSpell() {
    if (this.bulletMode !== 'SPELLCAST') return;
    const runes = Math.max(1, this.spellRunesDrawn);
    const dmg = SPELL_RUNE_DAMAGE[runes] || 30;
    const target = this.enemies[this.activeEnemyIndex]?.alive
      ? this.enemies[this.activeEnemyIndex]
      : this._livingEnemies()[0];

    // Resume time to 1.0x immediately & restore full world color!
    this.bulletMode = 'NONE';
    this.spellRunesDrawn = 0;
    this.runeGuideGroup.visible = false;
    this.timeScale = 1.0;
    this.audio.playSpellRelease();

    if (!target) return;

    // Launch vivid FULL-COLOR arcane bolt across the arena
    const startPos = new THREE.Vector3();
    this.leftHandMount.getWorldPosition(startPos);
    const endPos = target.inst.getTagWorld('tag_weakpoint');

    const boltGroup = new THREE.Group();
    const core = new THREE.Mesh(
      new THREE.OctahedronGeometry(0.14, 1),
      new THREE.MeshBasicMaterial({ color: 0x7df9ff })
    );
    const halo = new THREE.Mesh(
      new THREE.TorusGeometry(0.22, 0.03, 8, 20),
      new THREE.MeshBasicMaterial({ color: 0xd96bff, transparent: true, opacity: 0.85 })
    );
    boltGroup.add(core, halo);
    boltGroup.position.copy(startPos);
    this.scene.add(boltGroup);

    this.arcaneBolts.push({
      mesh: boltGroup,
      start: startPos,
      end: endPos,
      t: 0,
      target,
      damage: dmg,
      runes,
    });
  }

  _damageEnemy(enemy, amount, stagger) {
    if (!enemy.alive) return;
    enemy.hp = Math.max(0, enemy.hp - amount);
    enemy.hitFlash = 1.0;
    enemy.hpFill.scale.x = Math.max(0.001, enemy.hp / enemy.maxHp);
    enemy.hpFill.position.x = -0.32 * (1 - enemy.hp / enemy.maxHp);

    if (enemy.hp <= 0) {
      enemy.alive = false;
      enemy.animState = 'dead';
      enemy.inst.setEmissive(0xff4422, 0.8);
      this._spawnSparks(enemy.inst.getTagWorld('tag_weakpoint'), 0xff5a36, 26);
      if (this._livingEnemies().length === 0) {
        this.sentenceState = 'CLEARED';
        this.cueGroup.visible = false;
        this.bulletMode = 'NONE';
        this.runeGuideGroup.visible = false;
        this.audio.playArenaClear();
      }
    } else if (stagger) {
      enemy.animState = 'stagger';
      enemy.animTime = 0;
    }
  }

  _applyPlayerDamage(amount) {
    this.playerHp = Math.max(0, this.playerHp - amount);
    this.damageFlash = 1.0;
    this.screenShake = 0.25;
    this.audio.playDamage();

    // CRITICAL RULE: Taking damage during reload OR spellcast bullet-time
    // IMMEDIATELY snaps bullet-time off (1.0x, full color restored)!
    if (this.bulletMode === 'RELOAD' || this.bulletMode === 'SPELLCAST') {
      this.bulletMode = 'NONE';
      this.reloadElapsed = 0;
      this.spellRunesDrawn = 0;
      this.runeGuideGroup.visible = false;
      this.timeScale = 1.0;
      this.worldDesatUniform.value = 0.0;
    }

    if (this.playerHp <= 0) {
      this.sentenceState = 'DEFEATED';
      this.cueGroup.visible = false;
    }
  }

  _spawnSparks(pos, hexColor, count = 12) {
    const mat = new THREE.MeshBasicMaterial({ color: hexColor });
    for (let i = 0; i < count; i++) {
      const m = new THREE.Mesh(new THREE.BoxGeometry(0.04, 0.04, 0.04), mat);
      m.position.copy(pos);
      const vel = new THREE.Vector3(
        (Math.random() - 0.5) * 4.2,
        Math.random() * 3.4 + 0.6,
        (Math.random() - 0.5) * 4.2
      );
      this.scene.add(m);
      this.sparks.push({ mesh: m, vel, life: 0.45 + Math.random() * 0.25 });
    }
  }

  // -------------------------------------------------------------------------
  // Main Frame Loop
  // -------------------------------------------------------------------------
  _tick(now) {
    const rawDt = Math.min(0.05, Math.max(0.001, (now - this._lastNow) / 1000));
    this._lastNow = now;
    this._rawTime += rawDt;

    // 1) Compute target timeScale & selective world greyscale
    let targetScale = 1.0;
    let targetDesat = 0.0;

    if (this.bulletMode === 'RELOAD') {
      targetScale = RELOAD_TIME_SCALE; // 0.25x
      targetDesat = 1.0;
      this.reloadElapsed += rawDt;
      if (this.reloadElapsed >= RELOAD_DURATION_REAL_S) {
        this.ammo = MAX_AMMO;
        this.bulletMode = 'NONE';
        this.reloadElapsed = 0;
        this.audio.playReloadClick(true);
      }
    } else if (this.bulletMode === 'SPELLCAST') {
      targetScale = SPELL_RUNE_SCALES[Math.min(4, this.spellRunesDrawn)];
      targetDesat = 1.0;
    } else if (this.sentenceState === 'PREPARE_CUE') {
      targetScale = CUE_BULLET_TIME_SCALE;
      targetDesat = 0.0;
    }

    // Hit-stop micro-freeze on combo impact
    if (this.hitStopTimer > 0) {
      this.hitStopTimer = Math.max(0, this.hitStopTimer - rawDt);
      this.timeScale = 0.05;
    } else if (targetScale === 0.0) {
      // Snap cleanly to exact 0.00x COMPLETE TIME STOP at Rune 4!
      this.timeScale = 0.0;
    } else {
      this.timeScale += (targetScale - this.timeScale) * Math.min(1, rawDt * 12.0);
    }

    this.worldDesatUniform.value +=
      (targetDesat - this.worldDesatUniform.value) * Math.min(1, rawDt * 10.0);

    const worldDt = rawDt * this.timeScale;
    this._worldTime += worldDt;

    // 2) Update audio & beat pulse
    const beatPhase = this.audio.update(rawDt, this.timeScale, this.bulletMode);

    // 3) Update player STAGE movement & camera look
    this._updatePlayerRig(rawDt);

    // 4) Update weapon rig (runs on rawDt so player hands & reload animation stay crisp!)
    this.weaponRig.update(rawDt, {
      reloading: this.bulletMode === 'RELOAD',
      bulletTime: this.bulletMode === 'RELOAD' || this.bulletMode === 'SPELLCAST',
    });

    // Subtle animated rune guide rotation (player-side, always crisp!)
    if (this.runeGuideGroup.visible) {
      this.runeGuideGroup.rotation.z = Math.sin(this._rawTime * 1.4) * 0.08;
    }

    // 5) Update world environment (frozen completely when worldDt === 0!)
    this._updateEnvironment(worldDt, rawDt);

    // 6) Update Clear Rhythmic Sentence & live moving/animated MD3 enemies
    if (this.started) {
      this._updateSentence(worldDt, rawDt, beatPhase);
      this._updateEnemies(worldDt, rawDt);
      this._updateProjectilesAndVfx(worldDt, rawDt);
    }

    // 7) Update HUD
    this._updateHUD();

    this.renderer.render(this.scene, this.camera);
  }

  _updatePlayerRig(rawDt) {
    // Gently return lateral dodge offset back toward center of STAGE playspace
    this.playerTargetOffset.x *= Math.pow(0.28, rawDt);
    this.playerOffset.lerp(this.playerTargetOffset, Math.min(1, rawDt * 11.0));
    this.playerRig.position.copy(this.playerOffset);

    // Screen shake decay
    if (this.screenShake > 0) {
      this.screenShake = Math.max(0, this.screenShake - rawDt * 1.8);
      this.playerRig.position.x += (Math.random() - 0.5) * this.screenShake * 0.14;
      this.playerRig.position.y += (Math.random() - 0.5) * this.screenShake * 0.10;
    }

    if (!this.renderer.xr.isPresenting) {
      this.camera.rotation.order = 'YXZ';
      this.camera.rotation.y = this.yaw;
      this.camera.rotation.x = this.pitch;
    } else {
      // VR head-lean physical dodge detection inside STAGE
      const headX = this.camera.position.x;
      if (Math.abs(headX) > 0.32 && this.sentenceState === 'PREPARE_CUE') {
        this.triggerDodge(Math.sign(headX));
      }
    }

    // Damage flash decay
    if (this.damageFlash > 0) {
      this.damageFlash = Math.max(0, this.damageFlash - rawDt * 2.6);
    }
  }

  _updateEnvironment(worldDt, rawDt) {
    // Phantom wall uniforms
    this.phantomWallUniforms.uTime.value = this._worldTime;
    this.phantomWallUniforms.uBeatPulse.value = this.audio.beatPulse;
    this.phantomWallUniforms.uPlayerPos.value.copy(this.playerRig.position);

    const targetDissolve = this.sentenceState === 'CLEARED' ? 1.0 : 0.0;
    this.wallDissolve += (targetDissolve - this.wallDissolve) * Math.min(1, rawDt * 1.4);
    this.phantomWallUniforms.uDissolve.value = this.wallDissolve;
    this.phantomWallsMesh.visible = this.wallDissolve < 0.99;

    // Candlelight flicker & brazier flames (freeze cleanly at worldDt === 0!)
    if (worldDt > 0) {
      for (const c of this.candleLights) {
        c.light.intensity = 2.0 + Math.sin(this._worldTime * 8.5 + c.phase) * 0.35 + this.audio.beatPulse * 0.45;
      }
      for (const f of this.brazierFlames) {
        f.mesh.rotation.y += worldDt * 2.4;
        f.mesh.position.y = f.baseY + Math.sin(this._worldTime * 6.0 + f.phase) * 0.035;
      }
      // Dust motes drift smoothly and FREEZE at 0.00x time stop!
      const posAttr = this.dustMotes.geometry.getAttribute('position');
      const arr = posAttr.array;
      for (let i = 0; i < arr.length; i += 3) {
        const idx = i;
        arr[i] += Math.sin(this._worldTime * 0.7 + this.moteSeeds[idx]) * worldDt * 0.14;
        arr[i + 1] += this.moteSeeds[idx + 1] * worldDt;
        arr[i + 2] += this.moteSeeds[idx + 2] * worldDt;
        if (arr[i + 1] > 3.6) arr[i + 1] = 0.25;
      }
      posAttr.needsUpdate = true;
    }
  }

  _updateSentence(worldDt, rawDt, beatPhase) {
    const active = this.enemies[this.activeEnemyIndex];
    if (this.sentenceState === 'CLEARED' || this.sentenceState === 'DEFEATED') {
      this.navGroup.visible = false;
      this.cueGroup.visible = false;
      return;
    }

    if (!active || !active.alive) {
      this._advanceToNextEnemy();
      return;
    }

    // Update STAGE floor playspace navigation chevron pointing toward active attacker/cue
    this.navGroup.visible = true;
    this.navGroup.position.set(this.playerOffset.x, 0.03, this.playerOffset.z);
    const dx = active.inst.root.position.x - this.playerOffset.x;
    const dz = active.inst.root.position.z - this.playerOffset.z;
    const targetYaw = Math.atan2(-dx, -dz);
    this.navGroup.rotation.y = targetYaw;
    const pulseScale = 1.0 + this.audio.beatPulse * 0.16;
    this.navChevron.scale.set(pulseScale, 1, pulseScale);

    if (this.sentenceState === 'APPROACH') {
      this.cueGroup.visible = false;
      this.stateTimer -= worldDt;
      if (this.stateTimer <= 0) {
        // Launch ONE clear active cue for this attacker
        this.sentenceState = 'PREPARE_CUE';
        this.cueType = CUE_TYPES[(this.totalParries + this.totalDodges + active.index) % CUE_TYPES.length];
        this.cueDuration = 1.50;
        this.cueElapsed = 0.0;
        this.cueDodgeDir = Math.random() < 0.5 ? -1 : 1;
        active.animState = 'tell_strike';
        active.animTime = 0.0;

        // If CATCH_DIAMOND, spawn a visible enemy projectile flying toward the player
        if (this.cueType === 'CATCH_DIAMOND') {
          this._spawnEnemyProjectile(active);
        }
      }
    } else if (this.sentenceState === 'PREPARE_CUE') {
      // Cue progresses with worldDt — so during RELOAD (0.25x) it STILL advances
      // and CAN HIT the player if reload takes too long; at SPELLCAST Rune 4 (0.00x) it FREEZES!
      this.cueElapsed += worldDt;
      const t = Math.min(1.0, this.cueElapsed / this.cueDuration);

      // Position single spatial cue clearly between player and active attacker
      const enemyPos = active.inst.getTagWorld('tag_weakpoint');
      const playerEye = new THREE.Vector3(this.playerOffset.x, 1.42, this.playerOffset.z);
      const cuePos = playerEye.clone().lerp(enemyPos, 0.44);
      this.cueGroup.visible = true;
      this.cueGroup.position.copy(cuePos);
      this.cueGroup.lookAt(playerEye);

      // Converging beat ring shrinks cleanly from 2.4x down to 1.0x at t = 0.85
      const ringScale = Math.max(0.85, 2.45 - t * 1.72);
      this.cueApproachRing.scale.setScalar(ringScale);
      const inSweetSpot = t >= 0.64 && t <= 0.92;
      this.cueApproachRing.material.color.setHex(inSweetSpot ? 0xf8d45c : 0xffffff);
      this.cueTargetRing.material.color.setHex(inSweetSpot ? 0x62ffbe : 0xf6c95e);

      // Toggle cue-specific glyph
      this.cueParryRail.visible = this.cueType === 'PARRY_RAIL';
      this.cueDodgeArrow.visible = this.cueType === 'DODGE_LANE';
      this.cueCatchDiamond.visible = this.cueType === 'CATCH_DIAMOND';
      if (this.cueDodgeArrow.visible) {
        this.cueDodgeArrow.rotation.z = this.cueDodgeDir > 0 ? -Math.PI / 2 : Math.PI / 2;
      }
      if (this.cueCatchDiamond.visible) {
        this.cueCatchDiamond.rotation.y += worldDt * 4.5;
        this.cueCatchDiamond.rotation.x += worldDt * 3.0;
      }

      // Enemy strike lands if cue times out!
      if (this.cueElapsed >= this.cueDuration) {
        this._applyPlayerDamage(15);
        active.animState = 'idle';
        this.cueGroup.visible = false;
        if (this.playerHp > 0) {
          this._advanceToNextEnemy();
        }
      }
    } else if (this.sentenceState === 'COMBO_MODE') {
      // Keep converging beat ring on the SAME staggered enemy for follow-up combo hits!
      this.comboWindowTimer -= rawDt;
      const t = 1.0 - Math.max(0, this.comboWindowTimer / this.comboBeatSpan);
      const enemyPos = active.inst.getTagWorld('tag_weakpoint');
      const playerEye = new THREE.Vector3(this.playerOffset.x, 1.42, this.playerOffset.z);
      this.cueGroup.visible = true;
      this.cueGroup.position.copy(playerEye.clone().lerp(enemyPos, 0.50));
      this.cueGroup.lookAt(playerEye);

      this.cueParryRail.visible = true;
      this.cueDodgeArrow.visible = false;
      this.cueCatchDiamond.visible = false;
      this.cueParryRail.rotation.z = this.comboCount % 2 === 0 ? Math.PI * 0.22 : -Math.PI * 0.22;
      this.cueApproachRing.scale.setScalar(Math.max(0.85, 2.0 - t * 1.15));
      this.cueApproachRing.material.color.setHex(0xffbe42);
      this.cueTargetRing.material.color.setHex(0xff5a4a);

      if (this.comboWindowTimer <= 0) {
        this._advanceToNextEnemy();
      }
    }
  }

  _updateEnemies(worldDt, rawDt) {
    const active = this.enemies[this.activeEnemyIndex];

    for (const e of this.enemies) {
      if (!e.alive) {
        if (e.deathDrop < 2.2) {
          e.deathDrop += worldDt * 1.8;
          e.inst.root.position.y = -e.deathDrop;
          e.inst.root.rotation.x = Math.min(Math.PI * 0.45, e.deathDrop * 0.9);
        } else {
          e.inst.root.visible = false;
        }
        continue;
      }

      // Hit flash decay
      if (e.hitFlash > 0) {
        e.hitFlash = Math.max(0, e.hitFlash - rawDt * 4.5);
        e.inst.setEmissive(0xff6a30, e.hitFlash * 0.85);
      } else if (e === active && this.sentenceState === 'PREPARE_CUE') {
        e.inst.setEmissive(0xd93829, 0.25 + this.audio.beatPulse * 0.25);
      } else {
        e.inst.setEmissive(0x000000, 0);
      }

      // Continuous locomotion & spacing (strictly scaled by worldDt -> freezes at 0.00x!)
      if (worldDt > 0) {
        const isActive = e === active;
        let targetRadius = e.baseRadius;

        if (isActive && this.sentenceState === 'PREPARE_CUE') {
          targetRadius = 1.72; // step forward into strike range
        } else if (isActive && this.sentenceState === 'COMBO_MODE') {
          targetRadius = 1.68; // stay in front of player for follow-up combo
        } else {
          // Flanking/circling enemies continuously strafe around the player
          e.angle += e.strafeDir * e.strafeSpeed * worldDt;
          if (Math.abs(e.angle) > 1.28) e.strafeDir *= -1;
          targetRadius = e.baseRadius + Math.sin(this._worldTime * 1.4 + e.index * 2.1) * 0.35;
        }

        e.currentRadius += (targetRadius - e.currentRadius) * Math.min(1, worldDt * 3.5);
        this._placeEnemyAtPolar(e);

        // Drive real 36-frame MD3 vertex animations!
        e.animTime += worldDt;
        if (e.animState === 'tell_strike') {
          const normT = Math.min(1.0, this.cueElapsed / Math.max(0.1, this.cueDuration));
          e.inst.setClipTime('tell_strike', normT);
        } else if (e.animState === 'stagger') {
          const normT = Math.min(1.0, e.animTime / 0.72);
          e.inst.setClipTime('stagger', normT);
        } else {
          const idleLoop = (e.animTime * 1.15) % 1.0;
          e.inst.setClipTime('idle', idleLoop);
        }
      }

      // Keep HP bar facing camera
      e.hpGroup.lookAt(this.camera.getWorldPosition(new THREE.Vector3()));
    }
  }

  _spawnEnemyProjectile(enemy) {
    const startPos = enemy.inst.getTagWorld('tag_weapon');
    const mesh = new THREE.Mesh(
      new THREE.OctahedronGeometry(0.12, 0),
      attachDesaturateHook(
        new THREE.MeshBasicMaterial({ color: 0xff5e42 }),
        this.worldDesatUniform
      )
    );
    mesh.position.copy(startPos);
    this.scene.add(mesh);
    this.projectiles.push({
      mesh,
      start: startPos.clone(),
      t: 0,
      duration: this.cueDuration,
    });
  }

  _updateProjectilesAndVfx(worldDt, rawDt) {
    // Enemy projectiles (move with worldDt -> freeze completely at 0.00x!)
    const playerTarget = new THREE.Vector3(this.playerOffset.x, 1.38, this.playerOffset.z);
    for (let i = this.projectiles.length - 1; i >= 0; i--) {
      const p = this.projectiles[i];
      p.t += worldDt / p.duration;
      p.mesh.position.lerpVectors(p.start, playerTarget, Math.min(1, p.t));
      p.mesh.rotation.x += worldDt * 7.0;
      p.mesh.rotation.y += worldDt * 5.0;
      if (p.t >= 1.0) {
        this.scene.remove(p.mesh);
        this.projectiles.splice(i, 1);
      }
    }

    // Player full-color arcane bolts (always fast on rawDt!)
    for (let i = this.arcaneBolts.length - 1; i >= 0; i--) {
      const b = this.arcaneBolts[i];
      b.t += rawDt * 4.2;
      b.mesh.position.lerpVectors(b.start, b.end, Math.min(1, b.t));
      b.mesh.rotation.z += rawDt * 12.0;
      b.mesh.rotation.x += rawDt * 8.0;
      if (b.t >= 1.0) {
        this.scene.remove(b.mesh);
        this._damageEnemy(b.target, b.damage, true);
        this._spawnSparks(b.end, 0x7df9ff, 22);
        if (!b.target.alive) {
          this._advanceToNextEnemy();
        }
        this.arcaneBolts.splice(i, 1);
      }
    }

    // Impact sparks
    for (let i = this.sparks.length - 1; i >= 0; i--) {
      const sp = this.sparks[i];
      sp.life -= rawDt;
      sp.vel.y -= 9.0 * rawDt;
      sp.mesh.position.addScaledVector(sp.vel, rawDt);
      sp.mesh.scale.setScalar(Math.max(0.01, sp.life * 2.0));
      if (sp.life <= 0) {
        this.scene.remove(sp.mesh);
        this.sparks.splice(i, 1);
      }
    }
  }

  // -------------------------------------------------------------------------
  // Clean Uncluttered HUD Updates
  // -------------------------------------------------------------------------
  _updateWeaponUI() {
    if (this.dom.weaponLabel) {
      const name = this.weaponRig.instance?.entry?.name || this.weaponRig.weaponClass.toUpperCase();
      this.dom.weaponLabel.textContent = `${this.weaponRig.weaponClass.toUpperCase()} · ${name}`;
    }
    if (this.dom.classButtons) {
      for (const btn of this.dom.classButtons) {
        btn.classList.toggle('active', btn.dataset.weaponClass === this.weaponRig.weaponClass);
      }
    }
  }

  _setStatus(text) {
    if (this.dom.banner) this.dom.banner.textContent = text;
  }

  _updateHUD() {
    const active = this.enemies[this.activeEnemyIndex];
    const livingCount = this._livingEnemies().length;

    // 1) Crystal-clear Sentence Phase Banner
    let banner = '';
    let bannerClass = '';
    if (!this.started) {
      banner = 'READY — PRESS ENTER OSSUARY ARENA';
    } else if (this.sentenceState === 'CLEARED') {
      banner = 'ARENA CLEARED — PHANTOM WALLS DISSOLVED (PRESS X TO REPLAY)';
      bannerClass = 'cleared';
    } else if (this.sentenceState === 'DEFEATED') {
      banner = 'FALLEN IN THE OSSUARY — PRESS X TO RETRY';
      bannerClass = 'danger';
    } else if (this.bulletMode === 'RELOAD') {
      const pct = Math.round((this.reloadElapsed / RELOAD_DURATION_REAL_S) * 100);
      banner = `RELOAD BULLET TIME (VULNERABLE) — ${pct}% · WORLD 0.25×`;
      bannerClass = 'bullet';
    } else if (this.bulletMode === 'SPELLCAST') {
      if (this.spellRunesDrawn >= 4) {
        banner = 'SPELLCAST RUNE 4/4 — TIME STOPPED (0.00×) · PRESS F OR SPACE TO RELEASE';
        bannerClass = 'timestop';
      } else {
        banner = `SPELLCAST RUNE ${this.spellRunesDrawn}/4 — DRAW ${SPELL_RUNE_NAMES[this.spellRunesDrawn]} (1–4 / CLICK)`;
        bannerClass = 'bullet';
      }
    } else if (this.sentenceState === 'COMBO_MODE') {
      banner = `COMBO ON SAME ENEMY ×${this.comboCount} (${active?.name || ''}) — STRIKE ON BEAT!`;
      bannerClass = 'combo';
    } else if (this.sentenceState === 'PREPARE_CUE') {
      const cueWord =
        this.cueType === 'DODGE_LANE'
          ? 'DODGE LANE (A/D) OR PARRY ON BEAT'
          : this.cueType === 'CATCH_DIAMOND'
            ? 'INTERCEPT DIAMOND — CLEAR ON BEAT FOR COMBO'
            : 'PARRY CUT RAIL — CLEAR ON BEAT FOR COMBO';
      banner = `${active?.name?.toUpperCase() || 'ENEMY'} PREPARING → ${cueWord}`;
      bannerClass = 'cue';
    } else {
      banner = `ENEMIES CIRCLING (${livingCount}/3) — NEXT ATTACKER: ${active?.name?.toUpperCase() || ''}`;
    }

    if (this.dom.banner) {
      this.dom.banner.textContent = banner;
      this.dom.banner.className = `phase-banner ${bannerClass}`;
    }

    // 2) Live timeScale bar, HP bar, Ammo, Enemies count
    if (this.dom.hpFill) this.dom.hpFill.style.width = `${(this.playerHp / MAX_HP) * 100}%`;
    if (this.dom.hpText) this.dom.hpText.textContent = `${this.playerHp} / ${MAX_HP}`;

    if (this.dom.timeFill) this.dom.timeFill.style.width = `${Math.max(0, Math.min(1, this.timeScale)) * 100}%`;
    if (this.dom.timeText) {
      this.dom.timeText.textContent =
        this.timeScale <= 0.005 ? '0.00× TIME STOP' : `${this.timeScale.toFixed(2)}×`;
    }

    if (this.dom.ammoText) this.dom.ammoText.textContent = `${this.ammo} / ${MAX_AMMO}`;
    if (this.dom.enemiesText) {
      this.dom.enemiesText.textContent =
        livingCount > 0 ? `${livingCount} / ${this.enemies.length} (WALLS LOCKED)` : '0 / 3 (UNLOCKED)';
    }

    // 3) Spell rune progress bar
    if (this.dom.runeBar) {
      this.dom.runeBar.style.display = this.bulletMode === 'SPELLCAST' ? 'flex' : 'none';
      const pills = this.dom.runeBar.querySelectorAll('.rune-pill');
      pills.forEach((pill, idx) => {
        pill.classList.toggle('done', idx < this.spellRunesDrawn);
        pill.classList.toggle('next', idx === this.spellRunesDrawn);
      });
    }

    // 4) Screen overlays (red damage flash + subtle monochrome time-stop rim)
    if (this.dom.damageOverlay) {
      this.dom.damageOverlay.style.opacity = String(this.damageFlash * 0.72);
    }
    if (this.dom.bulletOverlay) {
      this.dom.bulletOverlay.style.opacity = String(this.worldDesatUniform.value * 0.55);
    }
  }
}

// Auto-boot when loaded from index.html in a browser
if (typeof window !== 'undefined' && typeof document !== 'undefined') {
  window.addEventListener('DOMContentLoaded', () => {
    const dom = {
      canvasHost: document.getElementById('canvas-host'),
      vrMount: document.getElementById('vr-mount'),
      startOverlay: document.getElementById('start-overlay'),
      startBtn: document.getElementById('start-btn'),
      resetBtn: document.getElementById('reset-btn'),
      setSelect: document.getElementById('set-select'),
      classButtons: Array.from(document.querySelectorAll('[data-weapon-class]')),
      weaponLabel: document.getElementById('weapon-label'),
      banner: document.getElementById('phase-banner'),
      hpFill: document.getElementById('hp-fill'),
      hpText: document.getElementById('hp-text'),
      timeFill: document.getElementById('time-fill'),
      timeText: document.getElementById('time-text'),
      ammoText: document.getElementById('ammo-text'),
      enemiesText: document.getElementById('enemies-text'),
      runeBar: document.getElementById('rune-bar'),
      damageOverlay: document.getElementById('damage-overlay'),
      bulletOverlay: document.getElementById('bullet-overlay'),
    };
    if (!dom.canvasHost) return;
    const app = new RhythmSentenceArena(dom);
    window.__vesperArena = app;
    app.init();
  });
}
