import * as THREE from '../../../tools/three_rhythm/node_modules/three/build/three.module.js';

// =============================================================================
// Prototype 05 — Tactical Metronome (Bar-Chunked Choreography Cards)
// Interactive 3D Three.js + Web Audio Prototype
// =============================================================================

const PLAYLIST_URL = '../../../audio/rhythm/playlist.json';
const BEATMAP_DIR = '../../../audio/rhythm/beatmaps/';
const AUDIO_ROOT = '../../../';

const CEILING_SPRING_Y = 2.32;
const CEILING_CAP_Y = 2.22;
const AISLE_HALF_W = 1.0;
const WALL_MARGIN = 0.12;
const MAX_X = AISLE_HALF_W - WALL_MARGIN; // 0.88 m
const EYE_HEIGHT = 1.62;
const STAGE_BLEND_THRESHOLD = 0.50;
const STAGE_BLEND_DURATION = 0.60;

// -----------------------------------------------------------------------------
// DOM References
// -----------------------------------------------------------------------------
const viewport = document.getElementById('viewport');
const vignetteEl = document.getElementById('vignette');
const fermataRimEl = document.getElementById('fermata-rim');
const trackSelect = document.getElementById('track-select');
const kitSelect = document.getElementById('kit-select');
const btnPlay = document.getElementById('btn-play');
const btnInversion = document.getElementById('btn-inversion');
const btnStrike = document.getElementById('btn-strike');
const btnReload = document.getElementById('btn-reload');
const btnSpell = document.getElementById('btn-spell');
const btnDash = document.getElementById('btn-dash');
const btnSlide = document.getElementById('btn-slide');
const btnVault = document.getElementById('btn-vault');
const btnPivot = document.getElementById('btn-pivot');
const btnReturn = document.getElementById('btn-return');
const btnTestNear = document.getElementById('btn-test-near');
const btnTestFar = document.getElementById('btn-test-far');
const cardTitleEl = document.getElementById('card-title');
const cardNextEl = document.getElementById('card-next');
const cardSlotsEl = document.getElementById('card-slots');
const toastEl = document.getElementById('status-toast');

const mBeat = document.getElementById('m-beat');
const mAudio = document.getElementById('m-audio');
const mRate = document.getElementById('m-rate');
const mDesync = document.getElementById('m-desync');
const mMove = document.getElementById('m-move');
const mHeadY = document.getElementById('m-heady');
const mHeadX = document.getElementById('m-headx');
const mTilt = document.getElementById('m-tilt');
const mVig = document.getElementById('m-vig');
const mDist = document.getElementById('m-dist');
const mRetMode = document.getElementById('m-retmode');
const mScore = document.getElementById('m-score');

let toastTimer = null;
function showToast(msg) {
  toastEl.textContent = msg;
  toastEl.style.opacity = '1';
  clearTimeout(toastTimer);
  toastTimer = setTimeout(() => { toastEl.style.opacity = '0'; }, 1800);
}

// -----------------------------------------------------------------------------
// Three.js Scene: 2 m Gothic Vaulted Dungeon Corridor + STAGE Boundary
// -----------------------------------------------------------------------------
const renderer = new THREE.WebGLRenderer({ antialias: true });
renderer.setPixelRatio(Math.min(window.devicePixelRatio, 2));
renderer.setSize(window.innerWidth, window.innerHeight);
renderer.toneMapping = THREE.ACESFilmicToneMapping;
renderer.toneMappingExposure = 1.15;
viewport.appendChild(renderer.domElement);

const scene = new THREE.Scene();
scene.background = new THREE.Color(0x0b0c10);
scene.fog = new THREE.FogExp2(0x0b0c10, 0.085);

const camera = new THREE.PerspectiveCamera(74, window.innerWidth / window.innerHeight, 0.05, 60);
const rigGroup = new THREE.Group();
rigGroup.add(camera);
scene.add(rigGroup);

// Lighting: Cool infirmary fill + warm oxblood/brass candlelight sconces
scene.add(new THREE.HemisphereLight(0x6d8e8a, 0x1e1816, 0.65));
const keyCandle = new THREE.PointLight(0xffb464, 2.4, 12, 1.4);
keyCandle.position.set(0.75, 1.85, -1.8);
scene.add(keyCandle);
const farCandle = new THREE.PointLight(0xff9c48, 2.0, 12, 1.5);
farCandle.position.set(-0.75, 1.85, -5.2);
scene.add(farCandle);
const tealFill = new THREE.PointLight(0x5ea69d, 1.1, 10, 1.6);
tealFill.position.set(0, 2.1, 1.2);
scene.add(tealFill);

// Materials (Vesper Ossuary palette: oxblood, tarnished brass, chalky bone, desaturated teal)
const stoneMat = new THREE.MeshStandardMaterial({ color: 0x2a2d30, roughness: 0.88, metalness: 0.08 });
const floorMat = new THREE.MeshStandardMaterial({ color: 0x243030, roughness: 0.82, metalness: 0.12 });
const brassMat = new THREE.MeshStandardMaterial({ color: 0x9c7b40, roughness: 0.42, metalness: 0.78 });
const boneMat = new THREE.MeshStandardMaterial({ color: 0xd9cfb8, roughness: 0.75, metalness: 0.05 });
const oxbloodMat = new THREE.MeshStandardMaterial({ color: 0x6b1d26, roughness: 0.85, metalness: 0.05 });

// 2.0 m wide corridor floor & 2.32 m vaulted ceiling
const floorMesh = new THREE.Mesh(new THREE.PlaneGeometry(2.0, 18.0), floorMat);
floorMesh.rotation.x = -Math.PI / 2;
floorMesh.position.set(0, 0, -4.0);
scene.add(floorMesh);

// 2 m tile grid markings on corridor floor
const gridHelper = new THREE.GridHelper(16, 16, 0x3d6b66, 0x1c2626);
gridHelper.position.set(0, 0.004, -4.0);
gridHelper.scale.set(0.125, 1, 1); // 2 m width
scene.add(gridHelper);

// Corridor side walls at x = +/-1.0 m, height 2.32 m spring
const wallGeo = new THREE.BoxGeometry(0.16, CEILING_SPRING_Y, 18.0);
const leftWall = new THREE.Mesh(wallGeo, stoneMat);
leftWall.position.set(-1.08, CEILING_SPRING_Y * 0.5, -4.0);
scene.add(leftWall);
const rightWall = new THREE.Mesh(wallGeo, stoneMat);
rightWall.position.set(1.08, CEILING_SPRING_Y * 0.5, -4.0);
scene.add(rightWall);

// Gothic vaulted ceiling ribs at 2.32 m spring height + pillars for Vault-Hops / Wall-Pivots
const ribGeo = new THREE.TorusGeometry(1.0, 0.065, 6, 18, Math.PI);
const pillarGeo = new THREE.BoxGeometry(0.24, CEILING_SPRING_Y, 0.24);
const bannerGeo = new THREE.PlaneGeometry(0.32, 1.05);
for (let z = 2; z >= -12; z -= 2.0) {
  const rib = new THREE.Mesh(ribGeo, stoneMat);
  rib.position.set(0, CEILING_SPRING_Y, z);
  scene.add(rib);

  for (const sx of [-1, 1]) {
    const pillar = new THREE.Mesh(pillarGeo, stoneMat);
    pillar.position.set(sx * 0.96, CEILING_SPRING_Y * 0.5, z);
    scene.add(pillar);

    // Brass sconce collar
    const sconce = new THREE.Mesh(new THREE.CylinderGeometry(0.04, 0.025, 0.14, 6), brassMat);
    sconce.position.set(sx * 0.84, 1.72, z);
    scene.add(sconce);

    // Oxblood cloth banner every 4 m
    if (Math.abs(z) % 4 === 0) {
      const banner = new THREE.Mesh(bannerGeo, oxbloodMat);
      banner.position.set(sx * 0.98, 1.35, z - 1.0);
      banner.rotation.y = sx > 0 ? -Math.PI / 2 : Math.PI / 2;
      scene.add(banner);
    }
  }
}

// -----------------------------------------------------------------------------
// Visible STAGE clearWalkingRoom() Boundary & Anchor Tile
// -----------------------------------------------------------------------------
const stageGroup = new THREE.Group();
const STAGE_W = 1.76; // Clamped inside 2.0 m corridor (matches clearWalkingRoom footprint)
const STAGE_D = 2.10;
const stageBorderGeo = new THREE.BufferGeometry().setFromPoints([
  new THREE.Vector3(-STAGE_W / 2, 0.015, -STAGE_D / 2),
  new THREE.Vector3( STAGE_W / 2, 0.015, -STAGE_D / 2),
  new THREE.Vector3( STAGE_W / 2, 0.015,  STAGE_D / 2),
  new THREE.Vector3(-STAGE_W / 2, 0.015,  STAGE_D / 2),
  new THREE.Vector3(-STAGE_W / 2, 0.015, -STAGE_D / 2)
]);
const stageBorder = new THREE.Line(
  stageBorderGeo,
  new THREE.LineBasicMaterial({ color: 0x66b8ad, transparent: true, opacity: 0.9 })
);
stageGroup.add(stageBorder);

// 0.5 m smooth-blend threshold ring around anchor (0, 0, 0)
const blendRing = new THREE.Mesh(
  new THREE.RingGeometry(STAGE_BLEND_THRESHOLD - 0.015, STAGE_BLEND_THRESHOLD + 0.015, 48),
  new THREE.MeshBasicMaterial({ color: 0xb89452, side: THREE.DoubleSide, transparent: true, opacity: 0.65 })
);
blendRing.rotation.x = -Math.PI / 2;
blendRing.position.y = 0.014;
stageGroup.add(blendRing);

// Anchor center marker
const anchorCross = new THREE.Mesh(
  new THREE.RingGeometry(0.06, 0.11, 4),
  new THREE.MeshBasicMaterial({ color: 0x66b8ad, side: THREE.DoubleSide })
);
anchorCross.rotation.x = -Math.PI / 2;
anchorCross.position.y = 0.016;
stageGroup.add(anchorCross);

// Brass corner pylons for STAGE boundary
for (const [cx, cz] of [[-1, -1], [1, -1], [1, 1], [-1, 1]]) {
  const pylon = new THREE.Mesh(new THREE.CylinderGeometry(0.018, 0.024, 0.28, 6), brassMat);
  pylon.position.set(cx * STAGE_W / 2, 0.14, cz * STAGE_D / 2);
  stageGroup.add(pylon);
}

// Live tether from player foot to anchor
const tetherGeo = new THREE.BufferGeometry().setFromPoints([
  new THREE.Vector3(0, 0.02, 0),
  new THREE.Vector3(0, 0.02, 0)
]);
const tetherLine = new THREE.Line(
  tetherGeo,
  new THREE.LineBasicMaterial({ color: 0xe2a452, transparent: true, opacity: 0.8 })
);
stageGroup.add(tetherLine);
scene.add(stageGroup);

// -----------------------------------------------------------------------------
// 3-Enemy Cluster (Lead + 2 Flankers matching rhythm_group.hpp)
// -----------------------------------------------------------------------------
function makeWarden(colorHex, scale = 1.0) {
  const g = new THREE.Group();
  const body = new THREE.Mesh(
    new THREE.CylinderGeometry(0.18 * scale, 0.24 * scale, 1.15 * scale, 8),
    new THREE.MeshStandardMaterial({ color: colorHex, roughness: 0.72, metalness: 0.2 })
  );
  body.position.y = 0.65 * scale;
  g.add(body);

  const skull = new THREE.Mesh(new THREE.OctahedronGeometry(0.16 * scale, 1), boneMat);
  skull.position.y = 1.42 * scale;
  g.add(skull);

  const weaponPivot = new THREE.Group();
  weaponPivot.position.set(0.26 * scale, 1.05 * scale, 0.12);
  const halberd = new THREE.Mesh(new THREE.BoxGeometry(0.05, 0.95 * scale, 0.05), brassMat);
  halberd.position.y = 0.25;
  weaponPivot.add(halberd);
  g.add(weaponPivot);

  const ring = new THREE.Mesh(
    new THREE.TorusGeometry(0.24 * scale, 0.016, 6, 18),
    new THREE.MeshBasicMaterial({ color: 0x66b8ad, transparent: true, opacity: 0.0 })
  );
  ring.position.set(0, 1.15 * scale, 0.26);
  g.add(ring);

  g.userData = { weaponPivot, ring, baseZ: 0, baseX: 0 };
  return g;
}

const leadWarden = makeWarden(0x522129, 1.05);
leadWarden.position.set(0.0, 0, -2.85);
leadWarden.userData.baseX = 0.0;
leadWarden.userData.baseZ = -2.85;
scene.add(leadWarden);

const flankLeft = makeWarden(0x2e3b3a, 0.90);
flankLeft.position.set(-0.68, 0, -3.55);
flankLeft.userData.baseX = -0.68;
flankLeft.userData.baseZ = -3.55;
scene.add(flankLeft);

const flankRight = makeWarden(0x2e3b3a, 0.90);
flankRight.position.set(0.68, 0, -3.55);
flankRight.userData.baseX = 0.68;
flankRight.userData.baseZ = -3.55;
scene.add(flankRight);

// -----------------------------------------------------------------------------
// Diegetic 3D Gothic Lancet Pips (Camera-Local, matching melee_cue.hpp)
// -----------------------------------------------------------------------------
const diegeticHud = new THREE.Group();
diegeticHud.position.set(0, 0.22, -0.68);
camera.add(diegeticHud);

function createLancetShape() {
  const s = new THREE.Shape();
  s.moveTo(0, -0.022);
  s.lineTo(0.013, -0.006);
  s.lineTo(0, 0.028);
  s.lineTo(-0.013, -0.006);
  s.closePath();
  return new THREE.ShapeGeometry(s);
}
const lancetGeo = createLancetShape();
const lancetPips = [];
for (let i = 0; i < 4; i++) {
  const mat = new THREE.MeshBasicMaterial({ color: 0xa6b0ab, side: THREE.DoubleSide });
  const mesh = new THREE.Mesh(lancetGeo, mat);
  mesh.position.set((i - 1.5) * 0.062, 0, 0);
  diegeticHud.add(mesh);
  lancetPips.push(mesh);
}

// 3D Spellcast Rune Sigil (3x3 grid shown during Spell Fermata)
const runeGroup = new THREE.Group();
runeGroup.position.set(0, -0.04, -0.58);
runeGroup.visible = false;
for (let r = -1; r <= 1; r++) {
  for (let c = -1; c <= 1; c++) {
    const dot = new THREE.Mesh(
      new THREE.OctahedronGeometry(0.012, 0),
      new THREE.MeshBasicMaterial({ color: 0x66b8ad })
    );
    dot.position.set(c * 0.075, r * 0.075, 0);
    runeGroup.add(dot);
  }
}
camera.add(runeGroup);

// -----------------------------------------------------------------------------
// Web Audio Engine: Real WAV + Lowpass + 1-Beat Ambient Fermata Drone + Fallback
// -----------------------------------------------------------------------------
class MetronomeAudio {
  constructor() {
    this.ctx = null;
    this.buffer = null;
    this.source = null;
    this.lowpass = null;
    this.musicGain = null;
    this.droneGain = null;
    this.droneOsc1 = null;
    this.droneOsc2 = null;
    this.playing = false;
    this.useProcedural = false;
    this.startCtxTime = 0;
    this.offsetSec = 0;
    this.fermataPausedAt = 0;
  }

  ensureContext() {
    if (this.ctx) return;
    const AudioCtx = window.AudioContext || window.webkitAudioContext;
    this.ctx = new AudioCtx();

    this.lowpass = this.ctx.createBiquadFilter();
    this.lowpass.type = 'lowpass';
    this.lowpass.frequency.value = 18000;

    this.musicGain = this.ctx.createGain();
    this.musicGain.gain.value = 0.72;
    this.lowpass.connect(this.musicGain);
    this.musicGain.connect(this.ctx.destination);

    // 1-beat gothic ambient drone (D2 + A2 organ/cello harmonic pair)
    this.droneGain = this.ctx.createGain();
    this.droneGain.gain.value = 0.0;
    const droneFilter = this.ctx.createBiquadFilter();
    droneFilter.type = 'lowpass';
    droneFilter.frequency.value = 460;
    this.droneGain.connect(droneFilter);
    droneFilter.connect(this.ctx.destination);

    this.droneOsc1 = this.ctx.createOscillator();
    this.droneOsc1.type = 'sawtooth';
    this.droneOsc1.frequency.value = 73.42; // D2
    this.droneOsc1.connect(this.droneGain);
    this.droneOsc1.start();

    this.droneOsc2 = this.ctx.createOscillator();
    this.droneOsc2.type = 'triangle';
    this.droneOsc2.frequency.value = 110.0; // A2
    this.droneOsc2.connect(this.droneGain);
    this.droneOsc2.start();
  }

  async loadWav(url) {
    this.ensureContext();
    try {
      const resp = await fetch(url);
      if (!resp.ok) throw new Error(`HTTP ${resp.status}`);
      const arr = await resp.arrayBuffer();
      this.buffer = await this.ctx.decodeAudioData(arr);
      this.useProcedural = false;
      return true;
    } catch {
      this.buffer = null;
      this.useProcedural = true;
      return false;
    }
  }

  start(atSec = 0) {
    this.ensureContext();
    if (this.ctx.state === 'suspended') this.ctx.resume();
    this.stopSourceOnly();
    this.offsetSec = atSec;
    this.startCtxTime = this.ctx.currentTime;
    this.playing = true;
    if (this.buffer && !this.useProcedural) {
      this.source = this.ctx.createBufferSource();
      this.source.buffer = this.buffer;
      this.source.loop = true;
      this.source.connect(this.lowpass);
      this.source.start(0, atSec % this.buffer.duration);
    }
  }

  stopSourceOnly() {
    if (this.source) {
      try { this.source.stop(); } catch {}
      this.source.disconnect();
      this.source = null;
    }
  }

  stop() {
    this.stopSourceOnly();
    this.playing = false;
    if (this.droneGain && this.ctx) {
      this.droneGain.gain.setTargetAtTime(0.0, this.ctx.currentTime, 0.05);
    }
  }

  currentTime() {
    if (!this.playing || !this.ctx) return this.offsetSec;
    return this.offsetSec + (this.ctx.currentTime - this.startCtxTime);
  }

  enterFermata(lockedSec) {
    this.ensureContext();
    this.fermataPausedAt = lockedSec;
    this.stopSourceOnly();
    const now = this.ctx.currentTime;
    this.lowpass.frequency.setTargetAtTime(620, now, 0.04);
    this.musicGain.gain.setTargetAtTime(0.16, now, 0.04);
    this.droneGain.gain.setTargetAtTime(0.22, now, 0.06);
  }

  exitFermata(resumeSec) {
    if (!this.ctx) return;
    const now = this.ctx.currentTime;
    this.lowpass.frequency.setTargetAtTime(18000, now, 0.04);
    this.musicGain.gain.setTargetAtTime(0.72, now, 0.04);
    this.droneGain.gain.setTargetAtTime(0.0, now, 0.05);
    if (this.playing) this.start(resumeSec);
  }

  playClick(accent = false) {
    if (!this.ctx || !this.playing) return;
    const now = this.ctx.currentTime;
    const osc = this.ctx.createOscillator();
    const g = this.ctx.createGain();
    osc.type = 'triangle';
    osc.frequency.setValueAtTime(accent ? 540 : 340, now);
    osc.frequency.exponentialRampToValueAtTime(120, now + 0.06);
    g.gain.setValueAtTime(accent ? 0.14 : 0.08, now);
    g.gain.exponentialRampToValueAtTime(0.001, now + 0.07);
    osc.connect(g);
    g.connect(this.ctx.destination);
    osc.start(now);
    osc.stop(now + 0.075);
  }
}

const audio = new MetronomeAudio();

// -----------------------------------------------------------------------------
// Prototype 05 Simulation State
// -----------------------------------------------------------------------------
const state = {
  tracks: [],
  activeTrack: null,
  beatmap: [],
  cards: [],
  kit: 'mixed',
  running: false,
  trackTime: 0,
  beatIndex: 0,
  lastBeatTriggered: -1,
  beatPeriod: 0.435,

  // Musical Fermata
  fermata: {
    active: false,
    kind: null, // 'reload' | 'spell'
    lockedBeat: 0,
    lockedTime: 0,
    elapsed: 0,
    autoDuration: 1.35,
    lastDesync: 0,
    enemyRate: 1.0
  },

  // Horizon-Stabilized Acrobatics
  acro: {
    optInInversion: false,
    move: 'Hold',
    startX: 0, startZ: 0,
    targetX: 0, targetZ: 0,
    fromYaw: 0, toYaw: 0,
    phase: 1,
    active: false,
    side: 1,
    curX: 0, curY: EYE_HEIGHT, curZ: 0,
    curYaw: 0, curPitchSpin: 0,
    vignette: 0
  },

  // STAGE-Aware Return
  stageReturn: {
    active: false,
    mode: 'Idle', // 'SmoothBlend' | 'BeatTimedRecall'
    elapsed: 0,
    duration: STAGE_BLEND_DURATION,
    startX: 0, startY: EYE_HEIGHT, startZ: 0, startYaw: 0
  },

  enemySimTime: 0,
  score: 0,
  streak: 0
};

function smoothstep(t) {
  t = Math.max(0, Math.min(1, t));
  return t * t * (3 - 2 * t);
}

// Build 4-beat Choreography Cards from real beatmap JSON
function buildCardsFromBeatmap(notes, kit, optInInversion) {
  const cards = [];
  const bars = Math.floor(notes.length / 4);
  for (let b = 0; b < bars; b++) {
    const slots = [];
    for (let s = 0; s < 4; s++) {
      const row = notes[b * 4 + s];
      const kitObj = row[kit] || row.mixed || { action: 'rest' };
      const act = (kitObj.action || 'rest').toLowerCase();
      const scored = (row.beat % 2 === 0);
      const energy = row.energy ?? 0.5;
      const accent = row.accent ?? 0.5;

      // Mirror native/rhythm_group.hpp flankLane()
      const pickup = (Math.floor(row.beat / 16) % 2) ? 0 : 2;
      const isStrike = (act === 'slash' || act === 'stab' || act === 'shot');
      const flankLane = (scored && isStrike && (row.beat % 4 === pickup) && (energy + 0.55 * accent >= 0.77))
        ? ((Math.floor(row.beat / 4) + Math.floor((row.phrase || 0) / 2)) % 2)
        : -1;

      const nextAct = s < 3 ? ((notes[b * 4 + s + 1][kit]?.action) || 'rest').toLowerCase() : 'rest';
      let acro = 'Hold';
      if (s === 1) {
        if (nextAct === 'counter' || nextAct === 'riposte') acro = 'Slide-Evade';
        else if (energy >= 0.65 || accent >= 0.70) acro = optInInversion ? 'Vault-Flip' : 'Vault-Hop';
        else acro = 'Snap-Dash';
      } else if (s === 3) {
        acro = (energy >= 0.55 || b % 2 === 1) ? 'Wall-Pivot' : 'Snap-Dash';
      }

      let label = scored && act !== 'rest'
        ? act.charAt(0).toUpperCase() + act.slice(1)
        : (acro !== 'Hold' ? acro : 'Beat-Hold');

      slots.push({
        slotIndex: s,
        beat: row.beat,
        timeS: row.time_s,
        action: act,
        scored,
        flankLane,
        acro,
        energy,
        accent,
        label
      });
    }
    cards.push({ barIndex: b, startBeat: slots[0].beat, slots });
  }
  return cards;
}

// Fallback synthetic beatmap if fetch is unavailable
function buildFallbackBeatmap() {
  const notes = [];
  const actions = ['intercept', 'rest', 'riposte', 'rest', 'slash', 'rest', 'shot', 'rest'];
  for (let i = 0; i < 128; i++) {
    notes.push({
      beat: i,
      time_s: i * 0.435,
      energy: 0.45 + 0.4 * Math.sin(i * 0.25),
      accent: (i % 4 === 0) ? 0.8 : 0.35,
      phrase: Math.floor(i / 16),
      mixed: { action: actions[i % actions.length] }
    });
  }
  return notes;
}

async function loadTrack(index) {
  const track = state.tracks[index];
  if (!track) return;
  state.activeTrack = track;
  state.trackTime = 0;
  state.beatIndex = 0;
  state.lastBeatTriggered = -1;

  try {
    const resp = await fetch(`${BEATMAP_DIR}${track.id}.json`);
    if (!resp.ok) throw new Error('beatmap fetch failed');
    const json = await resp.json();
    state.beatmap = json.notes || buildFallbackBeatmap();
  } catch {
    state.beatmap = buildFallbackBeatmap();
  }

  state.cards = buildCardsFromBeatmap(state.beatmap, state.kit, state.acro.optInInversion);
  if (state.beatmap.length >= 2) {
    state.beatPeriod = Math.max(0.25, state.beatmap[1].time_s - state.beatmap[0].time_s);
  }
  renderCardHud();

  const wavOk = await audio.loadWav(`${AUDIO_ROOT}${track.audio}`);
  mAudio.textContent = wavOk ? 'WAV Ready' : 'Procedural Fallback';
}

async function initPlaylist() {
  try {
    const resp = await fetch(PLAYLIST_URL);
    if (!resp.ok) throw new Error('playlist fetch failed');
    const manifest = await resp.json();
    state.tracks = manifest.tracks || [];
  } catch {
    state.tracks = [{ id: 'fallback', title: 'Practice Metronome (138 BPM)', audio: '', duration: 60 }];
  }

  trackSelect.innerHTML = '';
  state.tracks.forEach((t, idx) => {
    const opt = document.createElement('option');
    opt.value = String(idx);
    opt.textContent = `${t.title} (${t.bpm ? t.bpm.toFixed(1) : '138'} BPM)`;
    trackSelect.appendChild(opt);
  });
  await loadTrack(0);
}

// -----------------------------------------------------------------------------
// Tactical Actions: Fermata, Acrobatics, Strike, STAGE Return
// -----------------------------------------------------------------------------
function triggerFermata(kind) {
  if (state.fermata.active) {
    completeFermata();
    return;
  }
  state.fermata.active = true;
  state.fermata.kind = kind;
  state.fermata.lockedBeat = state.beatIndex;
  state.fermata.lockedTime = state.trackTime;
  state.fermata.elapsed = 0;
  state.fermata.enemyRate = 0.25;

  audio.enterFermata(state.trackTime);
  fermataRimEl.style.opacity = '1';
  runeGroup.visible = (kind === 'spell');
  btnReload.classList.toggle('active', kind === 'reload');
  btnSpell.classList.toggle('active', kind === 'spell');
  showToast(kind === 'reload'
    ? 'Musical Fermata: Breech/Lever Reload (0.25× enemy, 1-beat drone)'
    : 'Musical Fermata: Pointing to Cast Rune (0.25× enemy, 1-beat drone)');
}

function completeFermata() {
  if (!state.fermata.active) return;
  const resumeBeat = state.fermata.lockedBeat;
  const resumeTime = state.fermata.lockedTime;
  state.fermata.lastDesync = state.beatIndex - resumeBeat; // Always 0
  state.fermata.active = false;
  state.fermata.kind = null;
  state.fermata.enemyRate = 1.0;
  state.beatIndex = resumeBeat;
  state.trackTime = resumeTime;

  audio.exitFermata(resumeTime);
  fermataRimEl.style.opacity = '0';
  runeGroup.visible = false;
  btnReload.classList.remove('active');
  btnSpell.classList.remove('active');
  showToast(`Fermata Released -> Exact Beat #${resumeBeat} (Desync: 0)`);
}

function triggerAcro(moveName) {
  if (state.stageReturn.active) state.stageReturn.active = false;
  const a = state.acro;
  const actualMove = (moveName === 'Vault-Hop' && a.optInInversion) ? 'Vault-Flip' : moveName;
  a.move = actualMove;
  a.startX = a.curX;
  a.startZ = a.curZ;
  a.fromYaw = a.curYaw;
  a.side = -a.side;
  a.phase = 0;
  a.active = true;

  let tx = a.startX;
  let tz = a.startZ;
  if (actualMove === 'Snap-Dash') {
    tx += a.side * 0.56;
    tz = Math.max(-1.15, Math.min(0.6, tz - 0.28));
  } else if (actualMove === 'Slide-Evade') {
    tx += a.side * 0.42;
    tz = Math.max(-1.35, tz - 0.52);
  } else if (actualMove === 'Vault-Hop' || actualMove === 'Vault-Flip') {
    tx = (Math.abs(a.startX) < 0.25) ? a.side * 0.58 : -a.startX * 0.85;
    tz = Math.max(-1.25, tz - 0.42);
  } else if (actualMove === 'Wall-Pivot') {
    tx = a.side * (MAX_X - 0.04);
    tz = Math.min(0.55, tz + 0.35);
  }

  a.targetX = Math.max(-MAX_X, Math.min(MAX_X, tx));
  a.targetZ = Math.max(-1.45, Math.min(0.85, tz));
  // Face Lead Warden at (0, -2.85)
  a.toYaw = Math.atan2(-(0 - a.targetX), -(-2.85 - a.targetZ));
}

function triggerStrike() {
  if (state.fermata.active) {
    completeFermata();
    return;
  }
  const curCard = state.cards[Math.floor(state.beatIndex / 4) % Math.max(1, state.cards.length)];
  const slot = curCard?.slots[state.beatIndex % 4];
  const distToBeat = Math.abs(state.trackTime - (slot?.timeS ?? state.trackTime));
  const onBeat = distToBeat <= Math.min(0.14, 0.30 * state.beatPeriod);
  if (onBeat) {
    state.score += 100;
    state.streak += 1;
    showToast(`ON-BEAT ${slot?.label || 'STRIKE'}! (+100 · Streak ${state.streak})`);
  } else {
    state.streak = 0;
    showToast(`Off-beat (${(distToBeat * 1000).toFixed(0)} ms)`);
  }
}

function triggerStageReturn() {
  if (state.fermata.active) completeFermata();
  const a = state.acro;
  a.active = false;
  const dist = Math.hypot(a.curX, a.curZ);
  const r = state.stageReturn;
  r.active = true;
  r.elapsed = 0;
  r.startX = a.curX;
  r.startY = a.curY;
  r.startZ = a.curZ;
  r.startYaw = a.curYaw;
  if (dist < STAGE_BLEND_THRESHOLD) {
    r.mode = 'SmoothBlend';
    r.duration = STAGE_BLEND_DURATION;
    showToast(`STAGE Return: ${dist.toFixed(2)}m < 0.50m -> 0.6s Smooth Blend`);
  } else {
    r.mode = 'BeatTimedRecall';
    r.duration = state.beatPeriod;
    showToast(`STAGE Return: ${dist.toFixed(2)}m >= 0.50m -> 1-Beat Recall Step`);
  }
}

// -----------------------------------------------------------------------------
// Card HUD Rendering
// -----------------------------------------------------------------------------
function renderCardHud() {
  if (!state.cards.length) return;
  const barIdx = Math.floor(state.beatIndex / 4) % state.cards.length;
  const slotIdx = state.beatIndex % 4;
  const card = state.cards[barIdx];
  const nextCard = state.cards[(barIdx + 1) % state.cards.length];

  cardTitleEl.textContent = `Choreography Card — Bar ${barIdx + 1} (Beats ${card.startBeat}–${card.startBeat + 3})`;
  cardNextEl.textContent = `Next Bar: ${nextCard.slots.map(s => s.label).join(' → ')}`;

  cardSlotsEl.innerHTML = '';
  card.slots.forEach((slot, i) => {
    const div = document.createElement('div');
    const cls = ['slot'];
    if (i === slotIdx) cls.push('active');
    else if (i < slotIdx) cls.push('past');
    if (slot.flankLane >= 0) cls.push('flanker');
    div.className = cls.join(' ');
    div.innerHTML = `
      <div class="lancet-icon"></div>
      <div class="slot-beat">Beat ${i + 1}${slot.flankLane >= 0 ? ' · Flanker' : ''}</div>
      <div class="slot-label">${slot.label}</div>
      <div class="slot-sub">${slot.scored ? 'Scored' : 'Tactical Move'}</div>
    `;
    cardSlotsEl.appendChild(div);
  });
}

// -----------------------------------------------------------------------------
// Main Loop
// -----------------------------------------------------------------------------
let lastFrameMs = performance.now();

function tick(nowMs) {
  requestAnimationFrame(tick);
  const dt = Math.min(0.05, Math.max(0.001, (nowMs - lastFrameMs) / 1000));
  lastFrameMs = nowMs;

  // 1. Musical Clock & Fermata
  let enemyDt = dt;
  if (state.running) {
    if (state.fermata.active) {
      enemyDt = dt * 0.25;
      state.fermata.elapsed += dt;
      if (state.fermata.elapsed >= state.fermata.autoDuration) {
        completeFermata();
      }
    } else {
      if (audio.playing && !audio.useProcedural) {
        state.trackTime = audio.currentTime();
      } else {
        state.trackTime += dt;
      }
      // Find active beat index from real beat timestamps
      while (state.beatIndex + 1 < state.beatmap.length &&
             state.beatmap[state.beatIndex + 1].time_s <= state.trackTime) {
        state.beatIndex++;
      }
      if (state.beatIndex >= state.beatmap.length - 1) {
        state.beatIndex = 0;
        state.trackTime = 0;
        state.lastBeatTriggered = -1;
      }

      if (state.beatIndex !== state.lastBeatTriggered) {
        state.lastBeatTriggered = state.beatIndex;
        if (state.beatIndex + 1 < state.beatmap.length) {
          state.beatPeriod = Math.max(0.25, state.beatmap[state.beatIndex + 1].time_s - state.beatmap[state.beatIndex].time_s);
        }
        if (audio.useProcedural) audio.playClick(state.beatIndex % 4 === 0);

        // Auto-execute card's odd-beat tactical acrobatic if not returning
        const barIdx = Math.floor(state.beatIndex / 4) % Math.max(1, state.cards.length);
        const slot = state.cards[barIdx]?.slots[state.beatIndex % 4];
        if (slot && !slot.scored && slot.acro !== 'Hold' && !state.stageReturn.active) {
          triggerAcro(slot.acro);
        }
        renderCardHud();
      }
    }
  }
  state.enemySimTime += enemyDt;

  // 2. Acrobatics & STAGE Return Pose Evaluation
  const a = state.acro;
  const r = state.stageReturn;
  if (r.active) {
    r.elapsed += dt;
    const u = Math.min(1, r.elapsed / r.duration);
    const s = (r.mode === 'SmoothBlend') ? smoothstep(u) : (u < 0.15 ? 0 : smoothstep((u - 0.15) / 0.85));
    a.curX = r.startX * (1 - s);
    a.curY = r.startY + (EYE_HEIGHT - r.startY) * s;
    a.curZ = r.startZ * (1 - s);
    a.curYaw = r.startYaw * (1 - s);
    a.curPitchSpin = 0;
    a.vignette = (r.mode === 'SmoothBlend' ? 0.20 : 0.45) * Math.sin(Math.PI * u);
    if (u >= 1) {
      r.active = false;
      a.curX = 0; a.curY = EYE_HEIGHT; a.curZ = 0; a.curYaw = 0; a.vignette = 0;
      showToast(`Returned to STAGE Anchor (err 0.000 m)`);
    }
  } else if (a.active) {
    a.phase += dt / Math.max(0.25, state.beatPeriod);
    const u = Math.min(1, a.phase / 0.72);
    const s = smoothstep(u);
    const arc = Math.sin(Math.PI * u);

    a.curX = Math.max(-MAX_X, Math.min(MAX_X, a.startX + (a.targetX - a.startX) * s));
    a.curZ = a.startZ + (a.targetZ - a.startZ) * s;
    a.curYaw = a.fromYaw + (a.toYaw - a.fromYaw) * s;
    a.curY = EYE_HEIGHT;
    a.curPitchSpin = 0;

    if (a.move === 'Slide-Evade') {
      a.curY = EYE_HEIGHT - 0.62 * arc;
      a.vignette = 0.28 * arc;
    } else if (a.move === 'Vault-Hop') {
      a.curY = Math.min(CEILING_CAP_Y, EYE_HEIGHT + 0.46 * arc);
      a.vignette = 0.36 * arc;
    } else if (a.move === 'Vault-Flip') {
      a.curY = Math.min(CEILING_CAP_Y, EYE_HEIGHT + 0.42 * arc);
      a.curPitchSpin = (u > 0 && u < 1) ? 2 * Math.PI * s : 0;
      a.vignette = 0.55 * arc;
    } else if (a.move === 'Wall-Pivot') {
      a.curY = Math.min(CEILING_CAP_Y, EYE_HEIGHT + 0.18 * arc);
      a.vignette = 0.42 * arc;
    } else if (a.move === 'Snap-Dash') {
      a.vignette = 0.22 * arc;
    }

    if (u >= 1) {
      a.active = false;
      a.curY = EYE_HEIGHT;
      a.curPitchSpin = 0;
      a.vignette = 0;
    }
  } else {
    a.vignette *= 0.85;
  }

  // Apply horizon-stabilized rig transform
  rigGroup.position.set(a.curX, a.curY, a.curZ);
  rigGroup.rotation.set(a.curPitchSpin, a.curYaw, 0, 'YXZ');

  // Update STAGE floor tether
  const posAttr = tetherLine.geometry.attributes.position;
  posAttr.setXYZ(1, a.curX, 0.025, a.curZ);
  posAttr.needsUpdate = true;

  // 3. Animate 3-Enemy Cluster at enemySimTime (0.25x during Musical Fermata)
  const beatPulse = Math.max(0, 1 - ((state.trackTime % state.beatPeriod) / 0.16));
  const ePhase = state.enemySimTime * (Math.PI * 2 / Math.max(0.25, state.beatPeriod));
  leadWarden.position.z = leadWarden.userData.baseZ + Math.sin(ePhase * 0.5) * 0.14;
  leadWarden.userData.weaponPivot.rotation.x = -0.55 + Math.sin(ePhase) * 0.65;
  leadWarden.userData.ring.material.opacity = 0.25 + 0.55 * beatPulse;

  flankLeft.position.z = flankLeft.userData.baseZ + Math.cos(ePhase * 0.5) * 0.12;
  flankLeft.userData.weaponPivot.rotation.x = -0.35 + Math.cos(ePhase) * 0.45;
  flankRight.position.z = flankRight.userData.baseZ - Math.cos(ePhase * 0.5) * 0.12;
  flankRight.userData.weaponPivot.rotation.x = -0.35 - Math.cos(ePhase) * 0.45;

  // 4. Update 3D Diegetic Gothic Lancet Pips
  const activeSlot = state.beatIndex % 4;
  const barIdx = Math.floor(state.beatIndex / 4) % Math.max(1, state.cards.length);
  const curCard = state.cards[barIdx];
  lancetPips.forEach((pip, i) => {
    const slot = curCard?.slots[i];
    const isCur = (i === activeSlot);
    const scale = isCur ? 1.35 + 0.25 * beatPulse : 0.92;
    pip.scale.set(scale, scale, 1);
    if (isCur) pip.material.color.setHex(0xebe3cf);
    else if (i < activeSlot) pip.material.color.setHex(0x3d6b66);
    else if (slot && (slot.flankLane >= 0 || slot.action === 'block' || slot.action === 'intercept')) pip.material.color.setHex(0xd69847);
    else pip.material.color.setHex(0x9aa8a3);
  });

  if (runeGroup.visible) {
    runeGroup.rotation.z = state.fermata.elapsed * 1.4;
  }

  // 5. Update Telemetry & Vignette UI
  vignetteEl.style.opacity = String(Math.min(1, a.vignette * 1.35));
  const dist = Math.hypot(a.curX, a.curZ);
  const tiltDeg = Math.abs(Math.sin(a.curPitchSpin * 0.5)) * 180;

  mBeat.textContent = `${state.beatIndex} / Bar ${barIdx + 1}`;
  mAudio.textContent = state.fermata.active
    ? 'Fermata 1-Beat Drone'
    : (state.running ? (audio.useProcedural ? 'Procedural Synth' : 'WAV Synced') : 'Idle');
  mRate.textContent = `${state.fermata.enemyRate.toFixed(2)}×`;
  mRate.className = state.fermata.active ? 'badge-fermata' : '';
  mDesync.textContent = `${state.fermata.lastDesync} beats`;
  mMove.textContent = r.active ? `Return: ${r.mode}` : a.move;
  mHeadY.textContent = `${a.curY.toFixed(2)} m`;
  mHeadX.textContent = `${a.curX >= 0 ? '+' : ''}${a.curX.toFixed(2)} m`;
  mTilt.textContent = `${tiltDeg.toFixed(1)}°`;
  mVig.textContent = `${Math.round(a.vignette * 100)}%`;
  mDist.textContent = `${dist.toFixed(2)} m`;
  mRetMode.textContent = dist < STAGE_BLEND_THRESHOLD ? '<0.5m Blend (0.6s)' : '>=0.5m Beat Recall';
  mRetMode.className = dist < STAGE_BLEND_THRESHOLD ? '' : 'badge-warn';
  mScore.textContent = `${state.score} / ${state.streak}`;

  renderer.render(scene, camera);
}

// -----------------------------------------------------------------------------
// Input Bindings
// -----------------------------------------------------------------------------
btnPlay.addEventListener('click', () => {
  if (state.running) {
    state.running = false;
    audio.stop();
    btnPlay.textContent = 'Start Encounter';
  } else {
    state.running = true;
    audio.start(state.trackTime);
    btnPlay.textContent = 'Pause Encounter';
  }
});

trackSelect.addEventListener('change', async (e) => {
  const wasRunning = state.running;
  audio.stop();
  state.running = false;
  await loadTrack(Number(e.target.value));
  if (wasRunning) {
    state.running = true;
    audio.start(0);
  }
});

kitSelect.addEventListener('change', (e) => {
  state.kit = e.target.value;
  state.cards = buildCardsFromBeatmap(state.beatmap, state.kit, state.acro.optInInversion);
  renderCardHud();
});

btnInversion.addEventListener('click', () => {
  state.acro.optInInversion = !state.acro.optInInversion;
  btnInversion.textContent = `Inversion: ${state.acro.optInInversion ? 'ON' : 'OFF'} (I)`;
  btnInversion.classList.toggle('active', state.acro.optInInversion);
  state.cards = buildCardsFromBeatmap(state.beatmap, state.kit, state.acro.optInInversion);
  renderCardHud();
});

btnStrike.addEventListener('click', triggerStrike);
btnReload.addEventListener('click', () => triggerFermata('reload'));
btnSpell.addEventListener('click', () => triggerFermata('spell'));
btnDash.addEventListener('click', () => triggerAcro('Snap-Dash'));
btnSlide.addEventListener('click', () => triggerAcro('Slide-Evade'));
btnVault.addEventListener('click', () => triggerAcro('Vault-Hop'));
btnPivot.addEventListener('click', () => triggerAcro('Wall-Pivot'));
btnReturn.addEventListener('click', triggerStageReturn);

btnTestNear.addEventListener('click', () => {
  state.stageReturn.active = false;
  state.acro.active = false;
  state.acro.curX = 0.28;
  state.acro.curZ = -0.21; // dist = 0.35 m (< 0.50 m)
  state.acro.curYaw = 0.18;
  showToast('Positioned 0.35 m from anchor (< 0.50 m -> press E for 0.6s Blend)');
});

btnTestFar.addEventListener('click', () => {
  state.stageReturn.active = false;
  state.acro.active = false;
  state.acro.curX = 0.69;
  state.acro.curZ = -0.92; // dist = 1.15 m (>= 0.50 m)
  state.acro.curYaw = -0.55;
  showToast('Positioned 1.15 m from anchor (>= 0.50 m -> press E for Beat-Timed Recall)');
});

window.addEventListener('keydown', (e) => {
  if (e.repeat) return;
  const k = e.key.toLowerCase();
  if (k === ' ') { e.preventDefault(); triggerStrike(); }
  else if (k === 'r') triggerFermata('reload');
  else if (k === 'f') triggerFermata('spell');
  else if (k === '1') triggerAcro('Snap-Dash');
  else if (k === '2') triggerAcro('Slide-Evade');
  else if (k === '3') triggerAcro('Vault-Hop');
  else if (k === '4') triggerAcro('Wall-Pivot');
  else if (k === 'i') btnInversion.click();
  else if (k === 'e') triggerStageReturn();
});

window.addEventListener('resize', () => {
  camera.aspect = window.innerWidth / window.innerHeight;
  camera.updateProjectionMatrix();
  renderer.setSize(window.innerWidth, window.innerHeight);
});

initPlaylist().then(() => requestAnimationFrame(tick));
