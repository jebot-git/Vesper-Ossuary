import * as THREE from '../../../tools/three_rhythm/node_modules/three/build/three.module.js';

// ---------------------------------------------------------------------------
// Constants & Math (matching prototypes/rhythm_choreography/03_poly_tempo/sim.hpp)
// ---------------------------------------------------------------------------
const CORRIDOR_HALF_W = 1.0;       // 2.0 m aisle
const CEILING_VAULT_M = 2.32;
const MAX_HEAD_Y_M = 2.22;
const WALL_CLEARANCE_M = 0.12;
const MAX_COMFORT_ROLL_DEG = 28.0;
const GHOST_RETURN_S = 1.5;
const RUBATO_MIN_RATE = 0.35;
const RUBATO_SHOULDER = 0.14;
const ANCHOR_EYE_Y = 1.66;
const ANCHOR_POS = new THREE.Vector3(0, ANCHOR_EYE_Y, 0.35);

function clamp(v, lo, hi) { return Math.max(lo, Math.min(hi, v)); }
function smootherstep(x) {
  x = clamp(x, 0, 1);
  return x * x * x * (10 - 15 * x + 6 * x * x);
}
function bellRate(u) {
  u = clamp(u, 0, 1);
  let alpha = 0;
  if (u < RUBATO_SHOULDER) alpha = smootherstep(u / RUBATO_SHOULDER);
  else if (u > 1 - RUBATO_SHOULDER) alpha = smootherstep((1 - u) / RUBATO_SHOULDER);
  else {
    const mid = (u - RUBATO_SHOULDER) / (1 - 2 * RUBATO_SHOULDER);
    alpha = 0.97 + 0.03 * Math.sin(Math.PI * mid);
  }
  return 1.0 - (1.0 - RUBATO_MIN_RATE) * alpha;
}
function lowpassHz(rate) {
  const norm = clamp((rate - RUBATO_MIN_RATE) / (1.0 - RUBATO_MIN_RATE), 0, 1);
  return 1100 + 16900 * norm * norm;
}

// ---------------------------------------------------------------------------
// Audio Engine (Real WAV via Web Audio API + Elastic playbackRate + Lowpass + Procedural Fallback)
// ---------------------------------------------------------------------------
class PolyAudioEngine {
  constructor() {
    this.ctx = null;
    this.filter = null;
    this.gain = null;
    this.source = null;
    this.buffer = null;
    this.playing = false;
    this.useProcedural = false;
    this.rate = 1.0;
    this.lastPulseBeat = -1;
  }

  ensureContext() {
    if (!this.ctx) {
      const AC = window.AudioContext || window.webkitAudioContext;
      this.ctx = new AC();
      this.filter = this.ctx.createBiquadFilter();
      this.filter.type = 'lowpass';
      this.filter.frequency.value = 18000;
      this.filter.Q.value = 1.2;
      this.gain = this.ctx.createGain();
      this.gain.gain.value = 0.65;
      this.filter.connect(this.gain);
      this.gain.connect(this.ctx.destination);
    }
    if (this.ctx.state === 'suspended') this.ctx.resume();
  }

  async loadWav(url) {
    this.stopSource();
    this.buffer = null;
    this.useProcedural = false;
    try {
      const res = await fetch(url);
      if (!res.ok) throw new Error(`HTTP ${res.status}`);
      const arr = await res.arrayBuffer();
      this.ensureContext();
      this.buffer = await this.ctx.decodeAudioData(arr);
      return true;
    } catch {
      this.useProcedural = true;
      return false;
    }
  }

  stopSource() {
    if (this.source) {
      try { this.source.stop(); } catch {}
      try { this.source.disconnect(); } catch {}
      this.source = null;
    }
  }

  startAt(offsetSec) {
    this.ensureContext();
    this.stopSource();
    this.playing = true;
    if (this.buffer && !this.useProcedural) {
      const src = this.ctx.createBufferSource();
      src.buffer = this.buffer;
      src.loop = true;
      src.playbackRate.value = this.rate;
      src.connect(this.filter);
      src.start(0, offsetSec % this.buffer.duration);
      this.source = src;
    }
  }

  pause() {
    this.playing = false;
    this.stopSource();
  }

  setRubato(rate) {
    this.rate = clamp(rate, 0.25, 1.25);
    if (!this.ctx) return;
    const now = this.ctx.currentTime;
    if (this.source) this.source.playbackRate.setTargetAtTime(this.rate, now, 0.015);
    if (this.filter) this.filter.frequency.setTargetAtTime(lowpassHz(this.rate), now, 0.02);
  }

  // Subtle synth cue for hits and procedural fallback percussion
  triggerTone(freq, dur, type = 'triangle', vol = 0.16) {
    if (!this.ctx || !this.playing) return;
    const now = this.ctx.currentTime;
    const osc = this.ctx.createOscillator();
    const env = this.ctx.createGain();
    osc.type = type;
    osc.frequency.setValueAtTime(freq * (0.55 + 0.45 * this.rate), now);
    env.gain.setValueAtTime(vol, now);
    env.gain.exponentialRampToValueAtTime(0.001, now + dur);
    osc.connect(env);
    env.connect(this.filter);
    osc.start(now);
    osc.stop(now + dur + 0.02);
  }
}

// ---------------------------------------------------------------------------
// Three.js Scene: 2.0 m Gothic Infirmary Corridor + STAGE Ghost + Dual Hands
// ---------------------------------------------------------------------------
const viewport = document.getElementById('viewport');
const renderer = new THREE.WebGLRenderer({ antialias: true, powerPreference: 'high-performance' });
renderer.setPixelRatio(Math.min(window.devicePixelRatio, 2));
renderer.setSize(window.innerWidth, window.innerHeight);
renderer.toneMapping = THREE.ACESFilmicToneMapping;
renderer.toneMappingExposure = 1.1;
viewport.appendChild(renderer.domElement);

const scene = new THREE.Scene();
scene.background = new THREE.Color(0x0b0a0e);
scene.fog = new THREE.FogExp2(0x0b0a0e, 0.095);

const camera = new THREE.PerspectiveCamera(70, window.innerWidth / window.innerHeight, 0.05, 60);
camera.position.copy(ANCHOR_POS);
scene.add(camera);

// Lighting: cool infirmary fill + warm candlelight sconces
scene.add(new THREE.HemisphereLight(0x527a82, 0x261518, 0.72));
const candleLights = [];
for (let z = -8; z <= 4; z += 4) {
  const pl = new THREE.PointLight(0xffa452, 2.6, 8.5, 1.8);
  pl.position.set((z % 8 === 0 ? -0.82 : 0.82), 1.82, z);
  scene.add(pl);
  candleLights.push({ light: pl, base: 2.6, phase: z * 1.3 });
}

// Materials (Vesper Ossuary palette: oxblood, tarnished brass, chalky bone, desaturated teal)
const matStone = new THREE.MeshStandardMaterial({ color: 0x2c2930, roughness: 0.92, metalness: 0.05 });
const matBone = new THREE.MeshStandardMaterial({ color: 0xcfc6b6, roughness: 0.85, metalness: 0.06 });
const matOxblood = new THREE.MeshStandardMaterial({ color: 0x6e1b24, roughness: 0.78, metalness: 0.08 });
const matBrass = new THREE.MeshStandardMaterial({ color: 0xb68d48, roughness: 0.38, metalness: 0.78 });
const matTealGlow = new THREE.MeshStandardMaterial({
  color: 0x3fb8af, emissive: 0x248c84, emissiveIntensity: 1.4, roughness: 0.3, metalness: 0.2
});

// Corridor floor (2.0 m wide x 20 m long)
const floorMesh = new THREE.Mesh(new THREE.PlaneGeometry(2.0, 22), matStone);
floorMesh.rotation.x = -Math.PI / 2;
floorMesh.position.set(0, 0, -4);
scene.add(floorMesh);

// Side walls at x = +/- 1.0 m (height 2.32 m)
for (const side of [-1, 1]) {
  const wall = new THREE.Mesh(new THREE.BoxGeometry(0.12, CEILING_VAULT_M, 22), matStone);
  wall.position.set(side * (CORRIDOR_HALF_W + 0.06), CEILING_VAULT_M / 2, -4);
  scene.add(wall);

  // Wall-run brass rail indicator at y = 1.25 m
  const rail = new THREE.Mesh(new THREE.BoxGeometry(0.03, 0.06, 20), matBrass);
  rail.position.set(side * (CORRIDOR_HALF_W - 0.015), 1.25, -4);
  scene.add(rail);
}

// Vaulted ribs & oxblood banners every 2.0 m
for (let z = -12; z <= 4; z += 2.0) {
  const arch = new THREE.Mesh(new THREE.TorusGeometry(1.0, 0.075, 8, 18, Math.PI), matBone);
  arch.position.set(0, CEILING_VAULT_M - 0.05, z);
  scene.add(arch);

  for (const side of [-1, 1]) {
    const pilaster = new THREE.Mesh(new THREE.BoxGeometry(0.14, CEILING_VAULT_M, 0.14), matBone);
    pilaster.position.set(side * 0.96, CEILING_VAULT_M / 2, z);
    scene.add(pilaster);

    if (Math.abs(z) % 4 === 0) {
      const banner = new THREE.Mesh(new THREE.PlaneGeometry(0.36, 1.05), matOxblood);
      banner.position.set(side * 0.985, 1.55, z + 1.0);
      banner.rotation.y = side > 0 ? -Math.PI / 2 : Math.PI / 2;
      scene.add(banner);
    }
  }
}

// Glowing STAGE Ghost Footprint (clearWalkingRoom 2.16m x 2.16m clipped visually to corridor)
const ghostGroup = new THREE.Group();
ghostGroup.position.set(ANCHOR_POS.x, 0.015, ANCHOR_POS.z);
scene.add(ghostGroup);

const ghostMat = new THREE.LineBasicMaterial({ color: 0x3fb8af, transparent: true, opacity: 0.35 });
const ghostFillMat = new THREE.MeshBasicMaterial({
  color: 0x248c84, transparent: true, opacity: 0.08, side: THREE.DoubleSide
});
const ghostPlane = new THREE.Mesh(new THREE.PlaneGeometry(1.76, 2.16), ghostFillMat);
ghostPlane.rotation.x = -Math.PI / 2;
ghostGroup.add(ghostPlane);

const ghostPts = [];
const hw = 0.88, hd = 1.08;
for (let i = -4; i <= 4; i++) {
  const x = (i / 4) * hw;
  ghostPts.push(new THREE.Vector3(x, 0, -hd), new THREE.Vector3(x, 0, hd));
  const z = (i / 4) * hd;
  ghostPts.push(new THREE.Vector3(-hw, 0, z), new THREE.Vector3(hw, 0, z));
}
const ghostGrid = new THREE.LineSegments(new THREE.BufferGeometry().setFromPoints(ghostPts), ghostMat);
ghostGroup.add(ghostGrid);

// Anchor vertical beacon
const beaconMat = new THREE.MeshBasicMaterial({ color: 0x3fb8af, transparent: true, opacity: 0.25 });
const beacon = new THREE.Mesh(new THREE.CylinderGeometry(0.02, 0.02, 1.66, 12), beaconMat);
beacon.position.y = 0.83;
ghostGroup.add(beacon);

// Adversaries: Lead + Left Flanker + Right Flanker
function makeWarden(colorHex, accentHex, scale = 1.0) {
  const g = new THREE.Group();
  const body = new THREE.Mesh(
    new THREE.CylinderGeometry(0.18 * scale, 0.26 * scale, 1.38 * scale, 8),
    new THREE.MeshStandardMaterial({ color: colorHex, roughness: 0.72, metalness: 0.2 })
  );
  body.position.y = 0.69 * scale;
  g.add(body);
  const head = new THREE.Mesh(
    new THREE.OctahedronGeometry(0.16 * scale, 0),
    new THREE.MeshStandardMaterial({ color: 0xd8cfc0, roughness: 0.6 })
  );
  head.position.y = 1.54 * scale;
  g.add(head);
  const halo = new THREE.Mesh(
    new THREE.TorusGeometry(0.24 * scale, 0.022 * scale, 6, 16),
    new THREE.MeshStandardMaterial({ color: accentHex, emissive: accentHex, emissiveIntensity: 0.85 })
  );
  halo.position.y = 1.54 * scale;
  g.add(halo);
  g.userData = { halo, baseZ: 0, lunge: 0 };
  return g;
}

const leadEnemy = makeWarden(0x4c171e, 0xc8a25a, 1.05);
leadEnemy.position.set(0, 0, -2.25);
leadEnemy.userData.baseZ = -2.25;
scene.add(leadEnemy);

const leftFlanker = makeWarden(0x2d2432, 0xd43b49, 0.92);
leftFlanker.position.set(-0.66, 0, -1.75);
leftFlanker.userData.baseZ = -1.75;
scene.add(leftFlanker);

const rightFlanker = makeWarden(0x2d2432, 0xd43b49, 0.92);
rightFlanker.position.set(0.66, 0, -1.75);
rightFlanker.userData.baseZ = -1.75;
scene.add(rightFlanker);

// Dual First-Person Hands (head-relative -> demonstrates hand-reframe invariance)
const leftHand = new THREE.Group();
leftHand.position.set(-0.28, -0.22, -0.52);
camera.add(leftHand);
const runeNodes = [];
for (let r = 0; r < 3; r++) {
  for (let c = 0; c < 3; c++) {
    const node = new THREE.Mesh(
      new THREE.SphereGeometry(0.014, 10, 10),
      new THREE.MeshStandardMaterial({ color: 0x3fb8af, emissive: 0x1e6b66, emissiveIntensity: 0.5 })
    );
    node.position.set((c - 1) * 0.055, (1 - r) * 0.055, 0);
    leftHand.add(node);
    runeNodes.push(node);
  }
}

const rightHand = new THREE.Group();
rightHand.position.set(0.28, -0.22, -0.52);
camera.add(rightHand);
const blade = new THREE.Mesh(new THREE.BoxGeometry(0.032, 0.42, 0.014), matBrass);
blade.position.set(0, 0.16, -0.06);
blade.rotation.x = -0.28;
rightHand.add(blade);
const hilt = new THREE.Mesh(new THREE.BoxGeometry(0.11, 0.03, 0.04), matOxblood);
hilt.position.set(0, -0.04, -0.02);
rightHand.add(hilt);

// ---------------------------------------------------------------------------
// Prototype 03 Simulation State
// ---------------------------------------------------------------------------
const audio = new PolyAudioEngine();
const state = {
  tracks: [],
  currentTrack: null,
  notes: [],
  playing: false,
  autoPerform: true,
  musicTime: 0,
  beatIdx: 0,
  // Dual-hand scoring
  weaponHits: 0,
  casterStrokes: 0,
  flankerCounters: 0,
  lastAutoWeaponBeat: -1,
  lastAutoCasterKey: -1,
  lastAutoFlankerBeat: -1,
  weaponSwing: 0,
  casterPulse: 0,
  runeNodeIdx: 0,
  // Elastic Rubato
  rubatoActive: false,
  rubatoCause: 'Nominal',
  rubatoU: 0,
  rubatoNominalBeatS: 0.433,
  rubatoRate: 1.0,
  rubatoRealS: 0,
  rubatoLastStretch: 1.0,
  // Acrobatics & Ghost-Step Collapse
  inCombat: true,
  returning: false,
  returnElapsed: 0,
  maneuver: 'Grounded',
  maneuverSide: 1,
  maneuverStartPos: ANCHOR_POS.clone(),
  maneuverEndPos: ANCHOR_POS.clone(),
  maneuverStartYaw: 0,
  maneuverEndYaw: 0,
  lastTravelBeat: -1,
  travelCount: 0,
  currentPos: ANCHOR_POS.clone(),
  currentYaw: 0,
  currentRollRad: 0,
  returnStartPos: ANCHOR_POS.clone(),
  returnStartYaw: 0,
  returnStartRoll: 0,
  ghostAlpha: 0.18,
  forcedManeuver: null,
};

// ---------------------------------------------------------------------------
// DOM & Toast
// ---------------------------------------------------------------------------
const ui = {
  trackSelect: document.getElementById('trackSelect'),
  playBtn: document.getElementById('playBtn'),
  autoBtn: document.getElementById('autoBtn'),
  audioMode: document.getElementById('audioMode'),
  statWeapon: document.getElementById('statWeapon'),
  statCaster: document.getElementById('statCaster'),
  statSubdiv: document.getElementById('statSubdiv'),
  statFlank: document.getElementById('statFlank'),
  statBeat: document.getElementById('statBeat'),
  rubatoBadge: document.getElementById('rubatoBadge'),
  statRubatoCause: document.getElementById('statRubatoCause'),
  statStretch: document.getElementById('statStretch'),
  statFilter: document.getElementById('statFilter'),
  statManeuver: document.getElementById('statManeuver'),
  statRoll: document.getElementById('statRoll'),
  statHeadY: document.getElementById('statHeadY'),
  statWallClr: document.getElementById('statWallClr'),
  statGhost: document.getElementById('statGhost'),
  toast: document.getElementById('toast'),
  rubatoCanvas: document.getElementById('rubatoCanvas'),
  laneCanvas: document.getElementById('laneCanvas'),
};

let toastTimer = null;
function showToast(msg) {
  ui.toast.textContent = msg;
  ui.toast.classList.add('show');
  clearTimeout(toastTimer);
  toastTimer = setTimeout(() => ui.toast.classList.remove('show'), 1100);
}

// ---------------------------------------------------------------------------
// Playlist & Beatmap Loading
// ---------------------------------------------------------------------------
function makeFallbackNotes() {
  const notes = [];
  const period = 60 / 138;
  for (let i = 0; i < 256; i++) {
    const energy = 0.35 + 0.55 * (0.5 + 0.5 * Math.sin(i * 0.18));
    const accent = (i % 4 === 0) ? 0.82 : (i % 2 === 0 ? 0.55 : 0.32);
    const acts = ['block', 'counter', 'slash', 'stab', 'intercept', 'riposte', 'shot', 'slash'];
    notes.push({
      beat: i,
      time_s: i * period,
      energy,
      accent,
      phrase: Math.floor(i / 16),
      phrase_start: i % 16 === 0,
      rest: false,
      mixed: { action: i % 2 === 0 ? acts[(i / 2) % acts.length] : 'rest' }
    });
  }
  return notes;
}

async function loadTrack(index) {
  const track = state.tracks[index];
  if (!track) return;
  state.currentTrack = track;
  state.musicTime = 0;
  state.beatIdx = 0;
  state.lastTravelBeat = -1;
  ui.audioMode.textContent = 'Audio: Loading WAV…';

  try {
    const bmUrl = `../../../audio/rhythm/beatmaps/${track.id}.json`;
    const res = await fetch(bmUrl);
    const data = await res.json();
    state.notes = data.notes || makeFallbackNotes();
  } catch {
    state.notes = makeFallbackNotes();
  }

  const wavOk = await audio.loadWav(`../../../${track.audio}`);
  ui.audioMode.textContent = wavOk ? 'Audio: Real WAV + Rubato' : 'Audio: Synth Fallback';
  if (state.playing) audio.startAt(state.musicTime);
}

async function initPlaylist() {
  try {
    const res = await fetch('../../../audio/rhythm/playlist.json');
    const data = await res.json();
    state.tracks = data.tracks || [];
  } catch {
    state.tracks = [{ id: 'fallback', title: 'Procedural 138 BPM Fallback', audio: '' }];
  }
  ui.trackSelect.innerHTML = '';
  state.tracks.forEach((t, i) => {
    const opt = document.createElement('option');
    opt.value = String(i);
    opt.textContent = `${i + 1}. ${t.title}`;
    ui.trackSelect.appendChild(opt);
  });
  await loadTrack(0);
}

// ---------------------------------------------------------------------------
// Actions
// ---------------------------------------------------------------------------
function activePeriod() {
  if (state.notes.length < 2) return 0.434;
  const i = clamp(state.beatIdx, 0, state.notes.length - 2);
  return Math.max(0.25, state.notes[i + 1].time_s - state.notes[i].time_s);
}

function triggerRubato(cause) {
  state.rubatoActive = true;
  state.rubatoCause = cause;
  state.rubatoU = 0;
  state.rubatoRealS = 0;
  state.rubatoNominalBeatS = activePeriod();
  showToast(`Elastic Rubato: ${cause} (1.0× → 0.35× → 1.0×)`);
}

function triggerWeaponHit() {
  state.weaponHits++;
  state.weaponSwing = 1.0;
  audio.triggerTone(220, 0.11, 'sawtooth', 0.14);
}

function triggerCasterStroke() {
  state.casterStrokes++;
  state.casterPulse = 1.0;
  state.runeNodeIdx = (state.runeNodeIdx + 1) % runeNodes.length;
  audio.triggerTone(528 + state.runeNodeIdx * 44, 0.16, 'sine', 0.13);
}

function triggerFlankerCounter() {
  state.flankerCounters++;
  leftFlanker.userData.lunge = 0.0;
  rightFlanker.userData.lunge = 0.0;
  audio.triggerTone(340, 0.12, 'triangle', 0.15);
}

function triggerManeuver(kind) {
  if (!state.inCombat) reEngage();
  state.forcedManeuver = kind;
  startManeuverNow(kind);
  showToast(`Acrobatics: ${kind}`);
}

function startManeuverNow(kind) {
  state.maneuver = kind;
  state.maneuverSide = (state.travelCount % 2 === 0) ? 1 : -1;
  state.travelCount++;
  state.maneuverStartPos.copy(state.currentPos);
  state.maneuverStartYaw = state.currentYaw;
  const limitX = CORRIDOR_HALF_W - WALL_CLEARANCE_M;
  const targetX = kind === 'Grounded'
    ? state.maneuverSide * 0.25
    : state.maneuverSide * Math.min(0.76, limitX);
  const targetZ = clamp(-0.2 + (state.travelCount % 3) * 0.25, -0.5, 0.65);
  state.maneuverEndPos.set(targetX, ANCHOR_EYE_Y, targetZ);
  state.maneuverEndYaw = Math.atan2(-(leadEnemy.position.x - targetX), -(leadEnemy.position.z - targetZ));
}

function ceaseCombat() {
  if (state.returning) return;
  state.inCombat = false;
  state.returning = true;
  state.returnElapsed = 0;
  state.maneuver = 'Ghost-Step Collapse';
  state.returnStartPos.copy(state.currentPos);
  state.returnStartYaw = state.currentYaw;
  state.returnStartRoll = state.currentRollRad;
  showToast('Cease Combat → Ghost-Step Collapse (1.5 s)');
}

function reEngage() {
  state.inCombat = true;
  state.returning = false;
  state.maneuver = 'Grounded';
  state.ghostAlpha = 0.18;
  showToast('Re-Engaged Polyrhythmic Combat');
}

// Wire buttons & keyboard
ui.trackSelect.addEventListener('change', (e) => loadTrack(Number(e.target.value)));
ui.playBtn.addEventListener('click', () => {
  state.playing = !state.playing;
  ui.playBtn.textContent = state.playing ? '⏸ Pause' : '▶ Play';
  if (state.playing) audio.startAt(state.musicTime);
  else audio.pause();
});
ui.autoBtn.addEventListener('click', () => {
  state.autoPerform = !state.autoPerform;
  ui.autoBtn.textContent = `Auto-Perform: ${state.autoPerform ? 'ON' : 'OFF'}`;
  ui.autoBtn.classList.toggle('active', state.autoPerform);
});
document.getElementById('btnWeapon').addEventListener('click', triggerWeaponHit);
document.getElementById('btnCaster').addEventListener('click', triggerCasterStroke);
document.getElementById('btnFlank').addEventListener('click', triggerFlankerCounter);
document.getElementById('btnReload').addEventListener('click', () => triggerRubato('Reload'));
document.getElementById('btnSpell').addEventListener('click', () => triggerRubato('Spellcast'));
document.getElementById('btnWallRun').addEventListener('click', () => triggerManeuver('Banked Wall-Run'));
document.getElementById('btnCorkscrew').addEventListener('click', () => triggerManeuver('Corkscrew Dash'));
document.getElementById('btnCease').addEventListener('click', () => state.inCombat ? ceaseCombat() : reEngage());

window.addEventListener('keydown', (e) => {
  if (e.repeat) return;
  const k = e.key.toLowerCase();
  if (k === ' ' || k === 'j') { e.preventDefault(); triggerWeaponHit(); }
  else if (k === 'f' || k === 'k') triggerCasterStroke();
  else if (k === 'e') triggerFlankerCounter();
  else if (k === 'r') triggerRubato('Reload');
  else if (k === 'q') triggerRubato('Spellcast');
  else if (k === 'w') triggerManeuver('Banked Wall-Run');
  else if (k === 'd') triggerManeuver('Corkscrew Dash');
  else if (k === 'c') ceaseCombat();
  else if (k === 'g') reEngage();
  else if (k === 'a') ui.autoBtn.click();
});

// ---------------------------------------------------------------------------
// 2D Canvas Renderers: Rubato Bell Curve + Dual-Stream Polyrhythm Lane
// ---------------------------------------------------------------------------
function drawRubatoGraph() {
  const c = ui.rubatoCanvas;
  const ctx = c.getContext('2d');
  const w = c.width, h = c.height;
  ctx.clearRect(0, 0, w, h);

  // Reference lines: 1.0x and 0.35x
  ctx.strokeStyle = 'rgba(255,255,255,0.12)';
  ctx.lineWidth = 1;
  ctx.beginPath();
  ctx.moveTo(8, 12); ctx.lineTo(w - 8, 12);
  ctx.moveTo(8, h - 12); ctx.lineTo(w - 8, h - 12);
  ctx.stroke();

  // Bell curve plot
  ctx.strokeStyle = '#3fb8af';
  ctx.lineWidth = 2;
  ctx.beginPath();
  for (let i = 0; i <= 80; i++) {
    const u = i / 80;
    const r = bellRate(u);
    const x = 8 + u * (w - 16);
    const y = 12 + ((1.0 - r) / (1.0 - RUBATO_MIN_RATE)) * (h - 24);
    if (i === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y);
  }
  ctx.stroke();

  // Active playhead dot
  const ux = 8 + (state.rubatoActive ? state.rubatoU : 0) * (w - 16);
  const uy = 12 + ((1.0 - state.rubatoRate) / (1.0 - RUBATO_MIN_RATE)) * (h - 24);
  ctx.fillStyle = state.rubatoActive ? '#ffd166' : '#3fb8af';
  ctx.beginPath();
  ctx.arc(ux, uy, 4.5, 0, Math.PI * 2);
  ctx.fill();
}

function drawSplitLanes(contBeat, curEnergy) {
  const c = ui.laneCanvas;
  const ctx = c.getContext('2d');
  const w = c.width, h = c.height;
  ctx.clearRect(0, 0, w, h);

  const hitX = 112;
  const pxPerBeat = 115;

  // 3 horizontal streams
  const rows = [
    { y: 24, label: 'CASTER', color: '#3fb8af' },
    { y: 59, label: 'FLANK',  color: '#d43b49' },
    { y: 94, label: 'WEAPON', color: '#c8a25a' },
  ];

  rows.forEach((r) => {
    ctx.strokeStyle = 'rgba(255,255,255,0.08)';
    ctx.beginPath(); ctx.moveTo(64, r.y); ctx.lineTo(w - 10, r.y); ctx.stroke();
    ctx.fillStyle = r.color;
    ctx.font = '10px monospace';
    ctx.fillText(r.label, 10, r.y + 4);
  });

  // Hit receptor bar
  ctx.strokeStyle = 'rgba(227, 220, 205, 0.7)';
  ctx.lineWidth = 2;
  ctx.beginPath(); ctx.moveTo(hitX, 8); ctx.lineTo(hitX, h - 8); ctx.stroke();
  ctx.lineWidth = 1;

  const minBeat = Math.floor(contBeat) - 1;
  const maxBeat = Math.ceil(contBeat) + 6;

  // Draw beat grid lines
  for (let b = minBeat; b <= maxBeat; b++) {
    const x = hitX + (b - contBeat) * pxPerBeat;
    if (x < 64 || x > w) continue;
    ctx.strokeStyle = (b % 4 === 0) ? 'rgba(200,162,90,0.32)' : 'rgba(255,255,255,0.08)';
    ctx.beginPath(); ctx.moveTo(x, 8); ctx.lineTo(x, h - 8); ctx.stroke();
  }

  // Draw Caster (Half-Time or 3:2 Triplet) notes
  const spanMin = Math.floor(minBeat / 2) * 2;
  for (let s = spanMin; s <= maxBeat; s += 2) {
    const note = state.notes[clamp(s, 0, state.notes.length - 1)];
    const en = note ? note.energy : curEnergy;
    const isTriplet = en >= 0.65;
    const count = isTriplet ? 3 : 1;
    const step = 2.0 / count;
    for (let k = 0; k < count; k++) {
      const bPos = s + k * step;
      const x = hitX + (bPos - contBeat) * pxPerBeat;
      if (x < 64 || x > w - 8) continue;
      ctx.fillStyle = isTriplet ? '#64f0e4' : '#3fb8af';
      ctx.beginPath();
      ctx.moveTo(x, rows[0].y - 8);
      ctx.lineTo(x + 8, rows[0].y);
      ctx.lineTo(x, rows[0].y + 8);
      ctx.lineTo(x - 8, rows[0].y);
      ctx.closePath();
      ctx.fill();
    }
  }

  // Draw Flanker (+0.5 syncopation) and Weapon (quarter-note) notes
  for (let b = Math.max(0, minBeat); b <= Math.min(state.notes.length - 1, maxBeat); b++) {
    const n = state.notes[b];
    if (!n || n.rest) continue;

    // Weapon quarter-note accent on even beats
    const act = n.mixed?.action || 'rest';
    if (act !== 'rest') {
      const x = hitX + (b - contBeat) * pxPerBeat;
      if (x >= 64 && x <= w - 8) {
        ctx.fillStyle = '#c8a25a';
        ctx.fillRect(x - 24, rows[2].y - 9, 48, 18);
        ctx.fillStyle = '#120f14';
        ctx.font = 'bold 9px monospace';
        ctx.fillText(act.slice(0, 6).toUpperCase(), x - 20, rows[2].y + 3);
      }
    }

    // Flanker off-beat syncopation (+0.5)
    if (n.energy + 0.55 * n.accent >= 0.77 || n.accent >= 0.62) {
      const x = hitX + (b + 0.5 - contBeat) * pxPerBeat;
      if (x >= 64 && x <= w - 8) {
        ctx.fillStyle = '#d43b49';
        ctx.beginPath();
        ctx.arc(x, rows[1].y, 7, 0, Math.PI * 2);
        ctx.fill();
      }
    }
  }
}

// ---------------------------------------------------------------------------
// Main Animation Loop
// ---------------------------------------------------------------------------
let lastFrame = performance.now();

function animate(now) {
  requestAnimationFrame(animate);
  const dt = Math.min(0.05, (now - lastFrame) / 1000);
  lastFrame = now;

  // 1. Advance Elastic Rubato + Musical Clock
  let musicDt = dt;
  if (state.playing) {
    if (state.rubatoActive) {
      const r0 = bellRate(state.rubatoU);
      const uMid = clamp(state.rubatoU + 0.5 * (dt * r0) / state.rubatoNominalBeatS, 0, 1);
      const rMid = bellRate(uMid);
      musicDt = dt * rMid;
      state.rubatoRealS += dt;
      state.rubatoU += musicDt / state.rubatoNominalBeatS;
      state.rubatoRate = bellRate(state.rubatoU);
      if (state.rubatoU >= 1.0) {
        state.rubatoLastStretch = state.rubatoRealS / state.rubatoNominalBeatS;
        state.rubatoActive = false;
        state.rubatoCause = 'Nominal';
        state.rubatoRate = 1.0;
        state.rubatoU = 0;
      }
    } else {
      state.rubatoRate = 1.0;
    }
    audio.setRubato(state.rubatoRate);
    state.musicTime += musicDt;
  }

  // Locate current beat
  if (state.notes.length > 1) {
    const dur = state.notes[state.notes.length - 1].time_s + 0.5;
    if (state.musicTime >= dur) {
      state.musicTime -= dur;
      state.beatIdx = 0;
      state.lastTravelBeat = -1;
    }
    while (state.beatIdx + 1 < state.notes.length && state.musicTime >= state.notes[state.beatIdx + 1].time_s) {
      state.beatIdx++;
    }
  }

  const curNote = state.notes[state.beatIdx] || { beat: 0, time_s: 0, energy: 0.5, accent: 0.5, phrase: 0, rest: false };
  const period = activePeriod();
  const beatPhase = clamp((state.musicTime - curNote.time_s) / period, 0, 0.999);
  const contBeat = curNote.beat + beatPhase;

  // Procedural fallback percussion pulse
  if (state.playing && audio.useProcedural && curNote.beat !== audio.lastPulseBeat) {
    audio.lastPulseBeat = curNote.beat;
    audio.triggerTone(curNote.beat % 4 === 0 ? 110 : 82, 0.09, 'triangle', 0.14);
  }

  // 2. Auto-Perform Choreography (if enabled and playing)
  if (state.playing && state.autoPerform && state.inCombat) {
    if (curNote.beat !== state.lastAutoWeaponBeat && beatPhase < 0.15) {
      state.lastAutoWeaponBeat = curNote.beat;
      if ((curNote.mixed?.action || 'rest') !== 'rest' && !curNote.rest) {
        triggerWeaponHit();
      }
      // Demo Elastic Rubato periodically on phrase boundaries
      if (curNote.beat > 0 && curNote.beat % 16 === 8 && !state.rubatoActive) {
        triggerRubato((curNote.beat / 16) % 2 === 0 ? 'Reload' : 'Spellcast');
      }
    }
    // Caster half-time / 3:2 triplet strokes
    const isTriplet = curNote.energy >= 0.65;
    const count = isTriplet ? 3 : 1;
    const spanStart = Math.floor(contBeat / 2) * 2;
    const step = 2.0 / count;
    for (let k = 0; k < count; k++) {
      const target = spanStart + k * step;
      const key = Math.round(target * 6);
      if (Math.abs(contBeat - target) < 0.08 && key !== state.lastAutoCasterKey) {
        state.lastAutoCasterKey = key;
        triggerCasterStroke();
      }
    }
    // Flanker off-beat syncopations
    if ((curNote.energy + 0.55 * curNote.accent >= 0.77 || curNote.accent >= 0.62) &&
        beatPhase >= 0.46 && beatPhase <= 0.56 && curNote.beat !== state.lastAutoFlankerBeat) {
      state.lastAutoFlankerBeat = curNote.beat;
      const lane = (curNote.beat + curNote.phrase) & 1;
      (lane === 0 ? leftFlanker : rightFlanker).userData.lunge = 1.0;
      triggerFlankerCounter();
    }
  }

  // 3. Camera Acrobatics & Ghost-Step Collapse
  if (state.returning) {
    state.returnElapsed = Math.min(GHOST_RETURN_S, state.returnElapsed + dt);
    const tau = state.returnElapsed / GHOST_RETURN_S;
    const e = smootherstep(tau);
    state.currentPos.lerpVectors(state.returnStartPos, ANCHOR_POS, e);
    state.currentYaw = state.returnStartYaw * (1 - e);
    state.currentRollRad = state.returnStartRoll * (1 - e);
    state.ghostAlpha = Math.sin(Math.PI * clamp(tau, 0.05, 0.95));
    if (tau >= 1.0) {
      state.returning = false;
      state.currentPos.copy(ANCHOR_POS);
      state.currentYaw = 0;
      state.currentRollRad = 0;
      state.ghostAlpha = 0.22;
      state.maneuver = 'At STAGE Anchor';
    }
  } else if (state.inCombat && state.playing) {
    const travelBeat = (curNote.beat % 2 === 1) ? curNote.beat : curNote.beat - 1;
    if (travelBeat > state.lastTravelBeat && travelBeat >= 1) {
      state.lastTravelBeat = travelBeat;
      const autoKind = state.forcedManeuver ||
        (curNote.energy < 0.40 && curNote.accent < 0.55
          ? 'Grounded'
          : (curNote.accent >= 0.62 || state.travelCount % 2 === 1 ? 'Corkscrew Dash' : 'Banked Wall-Run'));
      state.forcedManeuver = null;
      startManeuverNow(autoKind);
    }
    const rawT = (curNote.beat % 2 === 1) ? beatPhase : 1.0;
    const t = clamp(rawT / 0.72, 0, 1);
    const smooth = t * t * (3 - 2 * t);
    state.currentPos.lerpVectors(state.maneuverStartPos, state.maneuverEndPos, smooth);
    state.currentYaw = state.maneuverStartYaw + (state.maneuverEndYaw - state.maneuverStartYaw) * smooth;
    state.currentRollRad = 0;

    if (t > 0 && t < 1) {
      const limitX = CORRIDOR_HALF_W - WALL_CLEARANCE_M;
      if (state.maneuver === 'Banked Wall-Run') {
        const wallX = state.maneuverSide * Math.min(0.80, limitX);
        const bow = Math.sin(Math.PI * t);
        state.currentPos.x = clamp(state.currentPos.x + (wallX - state.currentPos.x) * 0.72 * bow, -limitX, limitX);
        state.currentPos.y = Math.min(MAX_HEAD_Y_M, ANCHOR_EYE_Y + 0.34 * bow);
        state.currentRollRad = state.maneuverSide * THREE.MathUtils.degToRad(26.0) * bow;
      } else if (state.maneuver === 'Corkscrew Dash') {
        const helix = Math.sin(2 * Math.PI * t);
        const arc = Math.sin(Math.PI * t);
        state.currentPos.x = clamp(state.currentPos.x + state.maneuverSide * 0.22 * helix, -limitX, limitX);
        state.currentPos.y = Math.min(MAX_HEAD_Y_M, ANCHOR_EYE_Y + 0.38 * arc);
        state.currentRollRad = state.maneuverSide * THREE.MathUtils.degToRad(24.0) * helix;
      }
    }
    state.ghostAlpha = 0.16 + 0.08 * Math.sin(now * 0.003);
  }

  // Apply camera pose (YXZ order so roll stays pure horizon bank)
  camera.position.copy(state.currentPos);
  camera.rotation.order = 'YXZ';
  camera.rotation.set(0, state.currentYaw, state.currentRollRad);

  // Update STAGE ghost visibility
  ghostMat.opacity = clamp(state.ghostAlpha * 0.95, 0.12, 0.95);
  ghostFillMat.opacity = clamp(state.ghostAlpha * 0.25, 0.03, 0.28);
  beaconMat.opacity = clamp(state.ghostAlpha * 0.75, 0.1, 0.85);

  // Animate hands & enemies
  state.weaponSwing = Math.max(0, state.weaponSwing - dt * 5.0);
  state.casterPulse = Math.max(0, state.casterPulse - dt * 4.0);
  rightHand.rotation.x = -state.weaponSwing * 0.85 - (state.rubatoActive && state.rubatoCause === 'Reload' ? 0.55 : 0);
  rightHand.rotation.z = state.weaponSwing * 0.45;
  leftHand.position.y = -0.22 + Math.sin(now * 0.005) * 0.015 + state.casterPulse * 0.04;
  runeNodes.forEach((n, idx) => {
    const lit = idx === state.runeNodeIdx || (state.rubatoActive && state.rubatoCause === 'Spellcast');
    n.material.emissiveIntensity = lit ? (1.6 + state.casterPulse * 1.4) : 0.3;
  });

  // Enemies breathe & flankers lunge
  const pulse = Math.pow(Math.max(0, 1 - beatPhase * 2.2), 2);
  leadEnemy.position.z = leadEnemy.userData.baseZ + pulse * 0.12;
  [leftFlanker, rightFlanker].forEach((f) => {
    f.userData.lunge = Math.max(0, f.userData.lunge - dt * 3.5);
    f.position.z = f.userData.baseZ + f.userData.lunge * 0.55;
  });

  // Flicker sconces
  candleLights.forEach((c) => {
    c.light.intensity = c.base + Math.sin(now * 0.011 + c.phase) * 0.22;
  });

  // Update HUD text
  ui.statWeapon.textContent = String(state.weaponHits);
  ui.statCaster.textContent = String(state.casterStrokes);
  ui.statSubdiv.textContent = curNote.energy >= 0.65 ? 'Triplet (3:2)' : 'Half-Time (1:2)';
  ui.statFlank.textContent = String(state.flankerCounters);
  ui.statBeat.textContent = `${curNote.beat} · P${curNote.phrase}`;
  ui.rubatoBadge.textContent = `${state.rubatoRate.toFixed(2)}×`;
  ui.statRubatoCause.textContent = state.rubatoCause;
  ui.statStretch.textContent = `${state.rubatoLastStretch.toFixed(2)}×`;
  ui.statFilter.textContent = `${(lowpassHz(state.rubatoRate) / 1000).toFixed(1)} kHz`;
  ui.statManeuver.textContent = state.maneuver;
  const rollDeg = Math.abs(THREE.MathUtils.radToDeg(state.currentRollRad));
  ui.statRoll.textContent = `${rollDeg.toFixed(1)}° / ${MAX_COMFORT_ROLL_DEG.toFixed(1)}°`;
  ui.statHeadY.textContent = `${state.currentPos.y.toFixed(2)} m / ${CEILING_VAULT_M.toFixed(2)} m`;
  const wallClr = CORRIDOR_HALF_W - Math.abs(state.currentPos.x);
  ui.statWallClr.textContent = `${wallClr.toFixed(2)} m`;
  const anchorDist = state.currentPos.distanceTo(ANCHOR_POS);
  ui.statGhost.textContent = state.returning
    ? `Collapsing (${((state.returnElapsed / GHOST_RETURN_S) * 100).toFixed(0)}%)`
    : (anchorDist < 0.01 ? 'Locked at Anchor' : `Offset ${anchorDist.toFixed(2)} m`);

  drawRubatoGraph();
  drawSplitLanes(contBeat, curNote.energy);
  renderer.render(scene, camera);
}

window.addEventListener('resize', () => {
  camera.aspect = window.innerWidth / window.innerHeight;
  camera.updateProjectionMatrix();
  renderer.setSize(window.innerWidth, window.innerHeight);
});

initPlaylist().then(() => {
  requestAnimationFrame(animate);
});
