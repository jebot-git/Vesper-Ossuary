import * as THREE from 'three';

// -----------------------------------------------------------------------------
// Constants (matching sim.hpp & Vesper Ossuary native bounds)
// -----------------------------------------------------------------------------
const CORRIDOR_HALF_W = 1.0;        // 2.0 m aisle clearance
const CORRIDOR_CEILING_M = 2.32;    // 2.32 m corridor vault spring
const MAX_EYE_M = 2.22;             // >= 0.10 m head clearance
const BASE_EYE_M = 1.66;
const ANCHOR_POS = new THREE.Vector3(0, BASE_EYE_M, 0.25);

const STASIS_RATE = 0.15;
const SURGE_RATE = 1.25;
const APEX_RATE = 0.40;
const HEARTBEAT_PERIOD = 0.48;      // seconds real-time
const SUBPULSE_WINDOW = 0.11;       // +/- seconds

const STANCES = ['Blade Duel', 'Gun-Fu', 'Arcane Weave', 'Heavy Cleave'];
const QUADRANTS = ['North', 'East', 'South', 'West'];
const QUAD_POS = [
  new THREE.Vector3( 0.00, 0, -1.55), // N: Lead
  new THREE.Vector3( 0.66, 0, -0.25), // E: Right Flanker
  new THREE.Vector3( 0.00, 0,  1.55), // S: Rear / Overhead
  new THREE.Vector3(-0.66, 0, -0.25), // W: Left Flanker
];
const QUAD_ANGLES = [0, Math.PI * 0.5, Math.PI, -Math.PI * 0.5];

const smoothstep = (t) => {
  const c = Math.max(0, Math.min(1, t));
  return c * c * (3 - 2 * c);
};
const wrapAngle = (a) => {
  let x = (a + Math.PI) % (Math.PI * 2);
  if (x < 0) x += Math.PI * 2;
  return x - Math.PI;
};

// -----------------------------------------------------------------------------
// DOM Elements
// -----------------------------------------------------------------------------
const el = {
  canvas: document.getElementById('viewport'),
  vignette: document.getElementById('vignette'),
  blinkFlash: document.getElementById('blinkFlash'),
  trackSelect: document.getElementById('trackSelect'),
  playBtn: document.getElementById('playBtn'),
  inversionBtn: document.getElementById('inversionBtn'),
  stanceBadge: document.getElementById('stanceBadge'),
  stanzaLabel: document.getElementById('stanzaLabel'),
  actionLabel: document.getElementById('actionLabel'),
  stanzaPips: document.getElementById('stanzaPips'),
  wheelCenter: document.getElementById('wheelCenter'),
  qPaths: [
    document.getElementById('qN'),
    document.getElementById('qE'),
    document.getElementById('qS'),
    document.getElementById('qW'),
  ],
  valRate: document.getElementById('valRate'),
  valStasis: document.getElementById('valStasis'),
  valMove: document.getElementById('valMove'),
  valEye: document.getElementById('valEye'),
  valStage: document.getElementById('valStage'),
  valScore: document.getElementById('valScore'),
  valSurges: document.getElementById('valSurges'),
  valAudio: document.getElementById('valAudio'),
  heartbeatHud: document.getElementById('heartbeatHud'),
  hbTitle: document.getElementById('hbTitle'),
  hbCursor: document.getElementById('hbCursor'),
  compassBanner: document.getElementById('compassBanner'),
  compassInfo: document.getElementById('compassInfo'),
  feedback: document.getElementById('feedback'),
  beatFill: document.getElementById('beatFill'),
  strikeBtn: document.getElementById('strikeBtn'),
  reloadBtn: document.getElementById('reloadBtn'),
  spellBtn: document.getElementById('spellBtn'),
  vaultBtn: document.getElementById('vaultBtn'),
  somersaultBtn: document.getElementById('somersaultBtn'),
  ceaseBtn: document.getElementById('ceaseBtn'),
};

// Build 8 stanza pips
const pipEls = [];
for (let i = 0; i < 8; i++) {
  const d = document.createElement('div');
  d.className = 'pip' + (i % 2 === 0 ? ' even' : '');
  el.stanzaPips.appendChild(d);
  pipEls.push(d);
}

let feedbackTimer = 0;
function showFeedback(text, color = '#d4b47c') {
  el.feedback.textContent = text;
  el.feedback.style.color = color;
  el.feedback.style.opacity = '1';
  feedbackTimer = 0.55;
}

// -----------------------------------------------------------------------------
// Web Audio Engine (Real WAV + PlaybackRate + Lowpass + Heartbeat Sub-Pulse)
// -----------------------------------------------------------------------------
class RhythmAudio {
  constructor() {
    this.ctx = null;
    this.filter = null;
    this.gain = null;
    this.buffer = null;
    this.source = null;
    this.playing = false;
    this.trackTime = 0;
    this.usingFallback = true;
    this.lastHbCycle = -1;
  }

  ensureContext() {
    if (!this.ctx) {
      const AC = window.AudioContext || window.webkitAudioContext;
      this.ctx = new AC();
      this.filter = this.ctx.createBiquadFilter();
      this.filter.type = 'lowpass';
      this.filter.frequency.value = 18000;
      this.gain = this.ctx.createGain();
      this.gain.gain.value = 0.55;
      this.filter.connect(this.gain);
      this.gain.connect(this.ctx.destination);
    }
    if (this.ctx.state === 'suspended') this.ctx.resume();
  }

  async loadWav(url) {
    this.stopSource();
    this.buffer = null;
    this.usingFallback = true;
    el.valAudio.textContent = 'Decoding WAV…';
    try {
      this.ensureContext();
      const resp = await fetch(url);
      if (!resp.ok) throw new Error(`HTTP ${resp.status}`);
      const arr = await resp.arrayBuffer();
      this.buffer = await this.ctx.decodeAudioData(arr);
      this.usingFallback = false;
      el.valAudio.textContent = 'Real WAV';
      if (this.playing) this.startSource(this.trackTime);
    } catch {
      this.usingFallback = true;
      el.valAudio.textContent = 'Synth Fallback';
    }
  }

  startSource(offsetSec) {
    this.stopSource();
    if (!this.buffer || !this.ctx) return;
    const src = this.ctx.createBufferSource();
    src.buffer = this.buffer;
    src.loop = true;
    src.connect(this.filter);
    const safeOffset = ((offsetSec % this.buffer.duration) + this.buffer.duration) % this.buffer.duration;
    src.start(0, safeOffset);
    this.source = src;
  }

  stopSource() {
    if (this.source) {
      try { this.source.stop(); } catch {}
      try { this.source.disconnect(); } catch {}
      this.source = null;
    }
  }

  setPlaying(on, currentTrackTime) {
    this.ensureContext();
    this.playing = on;
    this.trackTime = currentTrackTime;
    if (on) {
      if (this.buffer) this.startSource(currentTrackTime);
    } else {
      this.stopSource();
    }
  }

  updateDilation(worldRate, inStasis) {
    if (!this.ctx) return;
    const now = this.ctx.currentTime;
    const audioRate = Math.max(0.35, Math.min(1.25, inStasis ? 0.38 : worldRate));
    if (this.source) {
      this.source.playbackRate.setTargetAtTime(audioRate, now, 0.03);
    }
    const cutoff = inStasis ? 420 : (worldRate > 1.05 ? 18000 : (worldRate < 0.7 ? 2400 : 16000));
    this.filter.frequency.setTargetAtTime(cutoff, now, 0.04);
  }

  playBeatClick(accent = false) {
    if (!this.ctx || !this.usingFallback) return;
    const now = this.ctx.currentTime;
    const osc = this.ctx.createOscillator();
    const g = this.ctx.createGain();
    osc.type = accent ? 'triangle' : 'sine';
    osc.frequency.setValueAtTime(accent ? 140 : 88, now);
    osc.frequency.exponentialRampToValueAtTime(42, now + 0.09);
    g.gain.setValueAtTime(accent ? 0.28 : 0.16, now);
    g.gain.exponentialRampToValueAtTime(0.001, now + 0.11);
    osc.connect(g);
    g.connect(this.filter);
    osc.start(now);
    osc.stop(now + 0.12);
  }

  playHeartbeat() {
    if (!this.ctx) return;
    const now = this.ctx.currentTime;
    const thump = (delay, freq, peak) => {
      const osc = this.ctx.createOscillator();
      const g = this.ctx.createGain();
      osc.type = 'sine';
      osc.frequency.setValueAtTime(freq, now + delay);
      osc.frequency.exponentialRampToValueAtTime(28, now + delay + 0.11);
      g.gain.setValueAtTime(0.001, now + delay);
      g.gain.linearRampToValueAtTime(peak, now + delay + 0.015);
      g.gain.exponentialRampToValueAtTime(0.001, now + delay + 0.14);
      osc.connect(g);
      g.connect(this.ctx.destination);
      osc.start(now + delay);
      osc.stop(now + delay + 0.15);
    };
    thump(0.0, 62, 0.42);      // LUB
    thump(0.11, 48, 0.28);     // DUB
  }

  playSurgeChime() {
    if (!this.ctx) return;
    const now = this.ctx.currentTime;
    const osc = this.ctx.createOscillator();
    const g = this.ctx.createGain();
    osc.type = 'sawtooth';
    osc.frequency.setValueAtTime(260, now);
    osc.frequency.exponentialRampToValueAtTime(780, now + 0.16);
    g.gain.setValueAtTime(0.16, now);
    g.gain.exponentialRampToValueAtTime(0.001, now + 0.22);
    osc.connect(g);
    g.connect(this.ctx.destination);
    osc.start(now);
    osc.stop(now + 0.23);
  }

  playBlinkWhoosh() {
    if (!this.ctx) return;
    const now = this.ctx.currentTime;
    const osc = this.ctx.createOscillator();
    const g = this.ctx.createGain();
    osc.type = 'triangle';
    osc.frequency.setValueAtTime(440, now);
    osc.frequency.exponentialRampToValueAtTime(110, now + 0.12);
    g.gain.setValueAtTime(0.18, now);
    g.gain.exponentialRampToValueAtTime(0.001, now + 0.14);
    osc.connect(g);
    g.connect(this.ctx.destination);
    osc.start(now);
    osc.stop(now + 0.15);
  }
}

const audio = new RhythmAudio();

// -----------------------------------------------------------------------------
// Three.js 2.0 m Dungeon Arena Scene
// -----------------------------------------------------------------------------
const renderer = new THREE.WebGLRenderer({ canvas: el.canvas, antialias: true });
renderer.setPixelRatio(Math.min(window.devicePixelRatio, 2));
renderer.setSize(window.innerWidth, window.innerHeight);
renderer.toneMapping = THREE.ACESFilmicToneMapping;
renderer.toneMappingExposure = 1.15;

const scene = new THREE.Scene();
scene.background = new THREE.Color(0x0d1014);
scene.fog = new THREE.FogExp2(0x0d1014, 0.12);

const camera = new THREE.PerspectiveCamera(74, window.innerWidth / window.innerHeight, 0.05, 40);
camera.position.copy(ANCHOR_POS);
scene.add(camera);

// Lighting: cool ward fill + warm candlelight
scene.add(new THREE.HemisphereLight(0x5d7d84, 0x261d18, 0.85));
const candle1 = new THREE.PointLight(0xffb46b, 3.2, 8.0);
candle1.position.set(-0.78, 1.85, -1.2);
scene.add(candle1);
const candle2 = new THREE.PointLight(0xffa055, 2.8, 8.0);
candle2.position.set(0.78, 1.85, 1.1);
scene.add(candle2);

// Materials (Infirmary palette: chalky bone, oxblood, tarnished brass, desaturated teal)
const stoneMat = new THREE.MeshStandardMaterial({ color: 0x35373c, roughness: 0.9, metalness: 0.05 });
const floorMat = new THREE.MeshStandardMaterial({ color: 0x2a292b, roughness: 0.85, metalness: 0.1 });
const brassMat = new THREE.MeshStandardMaterial({ color: 0xb99658, roughness: 0.35, metalness: 0.75 });
const oxbloodMat = new THREE.MeshStandardMaterial({ color: 0x7c1f24, roughness: 0.7, metalness: 0.15 });
const tealMat = new THREE.MeshStandardMaterial({ color: 0x3f8f88, roughness: 0.4, metalness: 0.2, emissive: 0x163d3a });
const boneMat = new THREE.MeshStandardMaterial({ color: 0xd9d1c2, roughness: 0.75, metalness: 0.05 });

// 2.0 m wide corridor floor & walls
const floorMesh = new THREE.Mesh(new THREE.PlaneGeometry(2.0, 8.4), floorMat);
floorMesh.rotation.x = -Math.PI / 2;
scene.add(floorMesh);

const gridHelper = new THREE.GridHelper(8, 16, 0x554b3d, 0x23252a);
gridHelper.position.y = 0.004;
scene.add(gridHelper);

// Corridor side walls at x = +/- 1.0 m (2.0 m aisle)
for (const side of [-1, 1]) {
  const wall = new THREE.Mesh(new THREE.BoxGeometry(0.14, CORRIDOR_CEILING_M, 8.4), stoneMat);
  wall.position.set(side * (CORRIDOR_HALF_W + 0.07), CORRIDOR_CEILING_M / 2, 0);
  scene.add(wall);

  // Vaulted ceiling ribs & pillars
  for (let z = -3.0; z <= 3.0; z += 1.5) {
    const pillar = new THREE.Mesh(new THREE.BoxGeometry(0.18, CORRIDOR_CEILING_M, 0.20), stoneMat);
    pillar.position.set(side * (CORRIDOR_HALF_W - 0.02), CORRIDOR_CEILING_M / 2, z);
    scene.add(pillar);
  }
}

// 2.32 m vaulted ceiling ribs + subtle 2.22 m clearance wire
for (let z = -3.0; z <= 3.0; z += 1.5) {
  const beam = new THREE.Mesh(new THREE.BoxGeometry(2.16, 0.12, 0.16), stoneMat);
  beam.position.set(0, CORRIDOR_CEILING_M + 0.06, z);
  scene.add(beam);
}
const ceilingSlab = new THREE.Mesh(new THREE.PlaneGeometry(2.2, 8.4), stoneMat);
ceilingSlab.rotation.x = Math.PI / 2;
ceilingSlab.position.y = CORRIDOR_CEILING_M + 0.01;
scene.add(ceilingSlab);

// Visible STAGE Playspace Origin Anchor (clearWalkingRoom footprint + beacon)
const stageGroup = new THREE.Group();
stageGroup.position.set(ANCHOR_POS.x, 0.01, ANCHOR_POS.z);
const stageBorder = new THREE.LineLoop(
  new THREE.BufferGeometry().setFromPoints([
    new THREE.Vector3(-0.76, 0, -0.76),
    new THREE.Vector3( 0.76, 0, -0.76),
    new THREE.Vector3( 0.76, 0,  0.76),
    new THREE.Vector3(-0.76, 0,  0.76),
  ]),
  new THREE.LineBasicMaterial({ color: 0x4fa8a0 })
);
stageGroup.add(stageBorder);
const stageRing = new THREE.Mesh(
  new THREE.RingGeometry(0.14, 0.19, 32),
  new THREE.MeshBasicMaterial({ color: 0xd4b47c, side: THREE.DoubleSide })
);
stageRing.rotation.x = -Math.PI / 2;
stageGroup.add(stageRing);
const stageBeacon = new THREE.Mesh(
  new THREE.CylinderGeometry(0.015, 0.015, 0.55, 8),
  new THREE.MeshBasicMaterial({ color: 0x4fa8a0, transparent: true, opacity: 0.45 })
);
stageBeacon.position.y = 0.275;
stageGroup.add(stageBeacon);
scene.add(stageGroup);

// 4-Quadrant Enemies (N Lead, E Flanker, S Rear/Overhead, W Flanker)
const enemies = [];
for (let q = 0; q < 4; q++) {
  const g = new THREE.Group();
  g.position.copy(QUAD_POS[q]);
  g.rotation.y = Math.atan2(-QUAD_POS[q].x, -QUAD_POS[q].z);

  const isLead = q === 0;
  const isRear = q === 2;
  const torso = new THREE.Mesh(
    new THREE.BoxGeometry(isLead ? 0.42 : 0.34, isLead ? 0.78 : 0.68, 0.24),
    isLead ? oxbloodMat : (isRear ? brassMat : stoneMat)
  );
  torso.position.y = isRear ? 1.28 : 1.05;
  g.add(torso);

  const head = new THREE.Mesh(new THREE.SphereGeometry(0.14, 12, 10), boneMat);
  head.position.y = isRear ? 1.80 : 1.58;
  g.add(head);

  const cueRing = new THREE.Mesh(
    new THREE.TorusGeometry(0.36, 0.025, 8, 28),
    new THREE.MeshBasicMaterial({ color: isRear ? 0xd4b47c : 0xe05258, transparent: true, opacity: 0.2 })
  );
  cueRing.position.set(0, isRear ? 1.35 : 1.18, 0.22);
  g.add(cueRing);

  scene.add(g);
  enemies.push({ group: g, cueRing, basePos: QUAD_POS[q].clone(), lunge: 0 });
}

// First-Person Hands mounted to camera (strict head-relative frameChange() invariance)
const handGroup = new THREE.Group();
camera.add(handGroup);

const rightHand = new THREE.Group();
rightHand.position.set(0.24, -0.24, -0.42);
const bladeMesh = new THREE.Mesh(new THREE.BoxGeometry(0.035, 0.035, 0.52), boneMat);
bladeMesh.position.z = -0.22;
const gunMesh = new THREE.Mesh(new THREE.BoxGeometry(0.05, 0.09, 0.24), brassMat);
gunMesh.position.z = -0.10;
const heavyMesh = new THREE.Mesh(new THREE.BoxGeometry(0.08, 0.14, 0.62), oxbloodMat);
heavyMesh.position.z = -0.26;
rightHand.add(bladeMesh, gunMesh, heavyMesh);
handGroup.add(rightHand);

const leftHand = new THREE.Group();
leftHand.position.set(-0.24, -0.22, -0.40);
const runeRing = new THREE.Mesh(
  new THREE.TorusGeometry(0.09, 0.012, 8, 24),
  new THREE.MeshBasicMaterial({ color: 0x4fa8a0 })
);
leftHand.add(runeRing);
handGroup.add(leftHand);

// -----------------------------------------------------------------------------
// Simulation State (mirrors sim.hpp)
// -----------------------------------------------------------------------------
const sim = {
  tracks: [],
  currentTrack: null,
  beatmap: null,
  playing: false,
  trackTime: 0,
  beatIndex: 0,
  lastProcessedBeat: -1,

  // Stance wheel
  currentStanza: -1,
  lockedStance: 0,
  consecutiveSame: 0,
  activeQuadrant: 0,
  activeAction: 'slash',
  scoredThisBeat: false,
  score: 0,
  combo: 0,

  // Breath-Hold Stasis
  stasisPhase: 'Idle', // Idle | Entering | Holding | Surging | Recovering
  stasisSource: 'None',
  stasisRate: 1.0,
  stasisTimer: 0,
  holdElapsed: 0,
  heartbeatClock: 0,
  surgeElapsed: 0,
  surgeTarget: 0.45,
  recoverStartRate: 0.15,
  surgesCount: 0,

  // StanzaMotion (Vault & Somersault + Heroic Hold + Downbeat Blink-Anchor)
  allowInversion: true,
  lastWasInversion: false,
  moveKind: 'Grounded', // Grounded | Vault | Somersault | Blink
  travelling: false,
  travelU: 1.0,
  startPos: ANCHOR_POS.clone(),
  landingPos: ANCHOR_POS.clone(),
  fromYaw: 0,
  toYaw: 0,
  curPos: ANCHOR_POS.clone(),
  curYaw: 0,
  curPitch: 0,
  recoil: 0,

  // Playspace Return
  returnPhase: 'None', // None | HeroicHold | BlinkedHome
  returnBlinkBeat: -1,
};

function getBeatPeriod(b) {
  const beats = sim.currentTrack?.beats;
  if (!beats || beats.length < 2) return 0.45;
  const i = Math.max(1, Math.min(b, beats.length - 1));
  return Math.max(0.18, beats[i] - beats[i - 1]);
}

function getBeatPerf(b) {
  if (sim.beatmap && sim.beatmap.notes && b >= 0 && b < sim.beatmap.notes.length) {
    const n = sim.beatmap.notes[b];
    return {
      energy: n.energy ?? 0.5,
      accent: n.accent ?? 0.5,
      phrase: n.phrase ?? 0,
      phraseStart: !!n.phrase_start,
      rest: !!n.rest,
    };
  }
  const p = sim.currentTrack?.performance?.[b];
  return {
    energy: p?.energy ?? 0.5,
    accent: p?.accent ?? 0.5,
    phrase: p?.phrase ?? 0,
    phraseStart: !!p?.phrase_start,
    rest: !!p?.rest,
  };
}

function chooseStance(stanzaIdx, perf) {
  let cand = 0;
  if (perf.energy >= 0.72 && perf.accent >= 0.58) cand = 3;      // Heavy Cleave
  else if (perf.energy >= 0.58) cand = 1;                        // Gun-Fu
  else if (perf.accent >= 0.45 || stanzaIdx % 4 === 2) cand = 2; // Arcane Weave
  else cand = 0;                                                 // Blade Duel

  if (sim.currentStanza >= 0 && cand === sim.lockedStance) {
    sim.consecutiveSame++;
    if (sim.consecutiveSame >= 2) {
      cand = (cand + 1) % 4;
      sim.consecutiveSame = 0;
    }
  } else {
    sim.consecutiveSame = 0;
  }
  sim.currentStanza = stanzaIdx;
  sim.lockedStance = cand;
}

function chooseQuadrantForBeat(b) {
  const beatInStanza = b % 8;
  const perf = getBeatPerf(b);
  if (beatInStanza === 6 && (perf.energy >= 0.62 || perf.accent >= 0.58 || sim.lockedStance === 3)) {
    return 2; // South: Rear/Overhead
  }
  if ((beatInStanza === 2 || beatInStanza === 4) && (perf.energy + 0.55 * perf.accent >= 0.62)) {
    return ((Math.floor(b / 8) + beatInStanza / 2) % 2 === 0) ? 1 : 3; // East / West Flanker
  }
  return 0; // North: Lead
}

function computeLandingForQuadrant(q) {
  const enemy = QUAD_POS[q];
  const ang = QUAD_ANGLES[q];
  const dir = new THREE.Vector3(Math.sin(ang), 0, Math.cos(ang));
  const raw = enemy.clone().addScaledVector(dir, 0.84);
  // Enforce 2.0 m aisle clearance (|x| <= 1.0 - 0.12 = 0.88 m)
  raw.x = Math.max(-0.84, Math.min(0.84, raw.x));
  raw.z = Math.max(-2.6, Math.min(2.6, raw.z));
  raw.y = BASE_EYE_M;
  return raw;
}

function startManeuver(targetQuad, forcedKind = null) {
  const perf = getBeatPerf(sim.beatIndex);
  sim.startPos.copy(sim.curPos);
  sim.fromYaw = sim.curYaw;
  sim.landingPos.copy(computeLandingForQuadrant(targetQuad));
  const lookDir = QUAD_POS[targetQuad].clone().sub(sim.landingPos);
  sim.toYaw = Math.atan2(-lookDir.x, -lookDir.z);

  if (forcedKind) {
    sim.moveKind = forcedKind;
    sim.lastWasInversion = (forcedKind === 'Somersault');
  } else {
    const wantSomersault = sim.allowInversion && !sim.lastWasInversion &&
      (targetQuad === 2 || sim.activeQuadrant === 2 || perf.energy >= 0.70);
    sim.moveKind = wantSomersault ? 'Somersault' : 'Vault';
    sim.lastWasInversion = (sim.moveKind === 'Somersault');
  }
  sim.travelling = true;
  sim.travelU = 0;
}

// -----------------------------------------------------------------------------
// Player Actions
// -----------------------------------------------------------------------------
function triggerStrike() {
  sim.recoil = 1.0;
  const beats = sim.currentTrack?.beats;
  if (!beats || !beats.length) return;
  const period = getBeatPeriod(sim.beatIndex);
  const tCur = beats[sim.beatIndex] ?? 0;
  const tNext = beats[Math.min(sim.beatIndex + 1, beats.length - 1)] ?? (tCur + period);
  const dist = Math.min(Math.abs(sim.trackTime - tCur), Math.abs(tNext - sim.trackTime)) / Math.max(0.15, sim.stasisRate);
  const windowSec = Math.min(0.125, 0.24 * period / Math.max(0.15, sim.stasisRate));

  if (dist <= 0.055) {
    sim.combo++;
    sim.score += 150 * Math.min(4, 1 + Math.floor(sim.combo / 4));
    showFeedback(`PERFECT · ${QUADRANTS[sim.activeQuadrant].toUpperCase()}`, '#d4b47c');
  } else if (dist <= windowSec) {
    sim.combo++;
    sim.score += 80;
    showFeedback(`GOOD · ${QUADRANTS[sim.activeQuadrant].toUpperCase()}`, '#4fa8a0');
  } else {
    sim.combo = 0;
    showFeedback('OFF-BEAT', '#ef6f74');
  }
  enemies[sim.activeQuadrant].lunge = -0.35;
}

function toggleStasis(source) {
  audio.ensureContext();
  if (sim.stasisPhase === 'Entering' || sim.stasisPhase === 'Holding') {
    // Complete reload/spellcast! Check heartbeat sub-pulse window.
    const mod = sim.heartbeatClock % HEARTBEAT_PERIOD;
    const dist = Math.min(mod, HEARTBEAT_PERIOD - mod);
    sim.stasisSource = 'None';
    if (dist <= SUBPULSE_WINDOW) {
      sim.stasisPhase = 'Surging';
      sim.stasisRate = SURGE_RATE;
      sim.surgeElapsed = 0;
      sim.surgeTarget = getBeatPeriod(sim.beatIndex);
      sim.surgesCount++;
      audio.playSurgeChime();
      showFeedback('1.25x CATCH-UP SURGE!', '#4fa8a0');
    } else {
      sim.stasisPhase = 'Recovering';
      sim.stasisTimer = 0;
      sim.recoverStartRate = sim.stasisRate;
      showFeedback('STASIS RELEASED', '#9a9284');
    }
    return;
  }
  sim.stasisSource = source;
  sim.stasisPhase = 'Entering';
  sim.stasisTimer = 0;
  sim.holdElapsed = 0;
  sim.heartbeatClock = 0;
  audio.lastHbCycle = -1;
  showFeedback(`${source.toUpperCase()} · BREATH-HOLD 0.15x`, '#4fa8a0');
}

function triggerCeaseCombat() {
  if (sim.returnPhase === 'HeroicHold') return;
  sim.returnPhase = 'HeroicHold';
  sim.returnBlinkBeat = sim.beatIndex + 1;
  sim.travelling = false;
  sim.moveKind = 'Heroic Hold';
  showFeedback('HEROIC HOLD · BLINK ON DOWNBEAT', '#d4b47c');
}

function executeDownbeatBlinkHome() {
  sim.curPos.copy(ANCHOR_POS);
  sim.startPos.copy(ANCHOR_POS);
  sim.landingPos.copy(ANCHOR_POS);
  sim.curYaw = 0;
  sim.fromYaw = 0;
  sim.toYaw = 0;
  sim.curPitch = 0;
  sim.travelling = false;
  sim.moveKind = 'Anchored';
  sim.returnPhase = 'BlinkedHome';
  audio.playBlinkWhoosh();

  // Crisp 90 ms dark-vignette blink
  el.blinkFlash.style.opacity = '0.92';
  setTimeout(() => { el.blinkFlash.style.opacity = '0'; }, 90);
  showFeedback('BLINK-ANCHOR · STAGE ORIGIN (0.00 m)', '#4fa8a0');
}

// -----------------------------------------------------------------------------
// Beat Progression & Frame Update
// -----------------------------------------------------------------------------
function onNewBeat(b) {
  const stanzaIdx = Math.floor(b / 8);
  const stanzaStart = b - (b % 8);
  const anchorPerf = getBeatPerf(stanzaStart);
  const beatPerf = getBeatPerf(b);

  if (stanzaIdx !== sim.currentStanza || beatPerf.phraseStart) {
    chooseStance(stanzaIdx, anchorPerf);
  }

  // Downbeat ends 1.25x Catch-Up Surge cleanly
  if (sim.stasisPhase === 'Surging') {
    sim.stasisPhase = 'Idle';
    sim.stasisRate = 1.0;
  }

  // Downbeat ends Heroic Hold with exact blink back to STAGE anchor
  if (sim.returnPhase === 'HeroicHold' && b >= sim.returnBlinkBeat) {
    executeDownbeatBlinkHome();
  }

  const isOdd = (b % 2) !== 0;
  audio.playBeatClick(!isOdd);

  if (sim.returnPhase === 'None') {
    if (!isOdd) {
      sim.activeQuadrant = chooseQuadrantForBeat(b);
      sim.activeAction = ['Slash', 'Shot', 'Weave', 'Cleave'][sim.lockedStance];
      enemies[sim.activeQuadrant].lunge = 0.25;
    } else {
      const nextQ = chooseQuadrantForBeat(b + 1);
      startManeuver(nextQ);
    }
  }
}

let lastNow = performance.now();

function animate(now) {
  requestAnimationFrame(animate);
  const realDt = Math.min(0.05, (now - lastNow) / 1000);
  lastNow = now;

  // 1. Update Breath-Hold Stasis state machine
  if (sim.stasisPhase === 'Entering') {
    sim.stasisTimer += realDt;
    sim.holdElapsed += realDt;
    sim.heartbeatClock += realDt;
    const u = smoothstep(sim.stasisTimer / 0.065);
    sim.stasisRate = 1.0 + (STASIS_RATE - 1.0) * u;
    if (sim.stasisTimer >= 0.065) {
      sim.stasisRate = STASIS_RATE;
      sim.stasisPhase = 'Holding';
    }
  } else if (sim.stasisPhase === 'Holding') {
    sim.holdElapsed += realDt;
    sim.heartbeatClock += realDt;
    sim.stasisRate = STASIS_RATE;
    if (sim.holdElapsed >= 2.8) {
      sim.stasisSource = 'None';
      sim.stasisPhase = 'Recovering';
      sim.stasisTimer = 0;
      sim.recoverStartRate = sim.stasisRate;
    }
  } else if (sim.stasisPhase === 'Surging') {
    sim.surgeElapsed += realDt;
    sim.stasisRate = SURGE_RATE;
    if (sim.surgeElapsed >= sim.surgeTarget) {
      sim.stasisPhase = 'Idle';
      sim.stasisRate = 1.0;
    }
  } else if (sim.stasisPhase === 'Recovering') {
    sim.stasisTimer += realDt;
    const u = smoothstep(sim.stasisTimer / 0.12);
    sim.stasisRate = sim.recoverStartRate + (1.0 - sim.recoverStartRate) * u;
    if (sim.stasisTimer >= 0.12) {
      sim.stasisPhase = 'Idle';
      sim.stasisRate = 1.0;
    }
  } else {
    sim.stasisRate = 1.0;
  }

  const inStasis = (sim.stasisPhase === 'Entering' || sim.stasisPhase === 'Holding');
  if (inStasis) {
    const cycle = Math.floor(sim.heartbeatClock / HEARTBEAT_PERIOD);
    if (cycle !== audio.lastHbCycle) {
      audio.lastHbCycle = cycle;
      audio.playHeartbeat();
    }
  }

  // 2. Apex slow-mo aim window during Vault / Somersault
  const inApex = sim.travelling && sim.travelU >= 0.32 && sim.travelU <= 0.62;
  const effectiveRate = (sim.stasisPhase !== 'Idle') ? sim.stasisRate : (inApex ? APEX_RATE : 1.0);
  audio.updateDilation(effectiveRate, inStasis);

  // 3. Advance track clock & beats
  let beatPhase = 0;
  if (sim.playing && sim.currentTrack) {
    sim.trackTime += realDt * effectiveRate;
    if (sim.trackTime >= sim.currentTrack.duration) {
      sim.trackTime -= sim.currentTrack.duration;
      sim.beatIndex = 0;
      sim.lastProcessedBeat = -1;
      if (audio.buffer) audio.startSource(sim.trackTime);
    }
    const beats = sim.currentTrack.beats;
    while (sim.beatIndex + 1 < beats.length && beats[sim.beatIndex + 1] <= sim.trackTime) {
      sim.beatIndex++;
    }
    if (sim.beatIndex !== sim.lastProcessedBeat) {
      sim.lastProcessedBeat = sim.beatIndex;
      onNewBeat(sim.beatIndex);
    }
    const t0 = beats[sim.beatIndex] ?? 0;
    const period = getBeatPeriod(sim.beatIndex);
    beatPhase = Math.max(0, Math.min(1, (sim.trackTime - t0) / period));
  }

  // 4. Evaluate StanzaMotion pose (Vault / Somersault / Heroic Hold)
  if (sim.travelling && sim.returnPhase === 'None') {
    const period = getBeatPeriod(sim.beatIndex);
    sim.travelU = Math.min(1.0, sim.travelU + (realDt * effectiveRate) / (period * 0.72));
    const s = smoothstep(sim.travelU);
    sim.curPos.lerpVectors(sim.startPos, sim.landingPos, s);
    sim.curYaw = sim.fromYaw + wrapAngle(sim.toYaw - sim.fromYaw) * s;

    const maxLift = (sim.moveKind === 'Somersault') ? 0.48 : 0.36;
    const lift = Math.max(0, Math.min(MAX_EYE_M - BASE_EYE_M, maxLift));
    sim.curPos.y = BASE_EYE_M + lift * Math.sin(Math.PI * sim.travelU);

    if (sim.moveKind === 'Somersault' && sim.allowInversion && lift >= 0.18) {
      sim.curPitch = -Math.PI * 2 * s;
    } else {
      sim.curPitch = 0;
    }

    if (sim.travelU >= 1.0) {
      sim.travelling = false;
      sim.curPos.copy(sim.landingPos);
      sim.curYaw = sim.toYaw;
      sim.curPitch = 0;
      sim.moveKind = 'Grounded';
    }
  }

  // Apply rigid camera transform (YXZ: yaw then pitch somersault)
  camera.position.copy(sim.curPos);
  camera.rotation.order = 'YXZ';
  camera.rotation.set(sim.curPitch, sim.curYaw, 0);

  // Update stance props & hand recoil (head-relative invariance)
  bladeMesh.visible = sim.lockedStance === 0 || sim.lockedStance === 2;
  gunMesh.visible = sim.lockedStance === 1;
  heavyMesh.visible = sim.lockedStance === 3;
  runeRing.rotation.z += realDt * (inStasis ? 5.0 : 1.5);
  runeRing.scale.setScalar(sim.lockedStance === 2 || sim.stasisSource === 'Spellcast' ? 1.25 : 0.75);
  sim.recoil = Math.max(0, sim.recoil - realDt * 4.5);
  rightHand.position.z = -0.42 - sim.recoil * 0.12;
  rightHand.rotation.x = -sim.recoil * 0.55;

  // Animate 4 quadrant enemies
  for (let q = 0; q < 4; q++) {
    const e = enemies[q];
    e.lunge *= Math.exp(-realDt * 8);
    const active = (q === sim.activeQuadrant);
    const pulse = active ? (0.45 + 0.55 * (1 - beatPhase)) : 0.12;
    e.cueRing.material.opacity = pulse;
    e.cueRing.scale.setScalar(active ? (1.0 + 0.18 * (1 - beatPhase)) : 0.85);
    const fwd = new THREE.Vector3(0, 0, 1).applyAxisAngle(new THREE.Vector3(0, 1, 0), e.group.rotation.y);
    e.group.position.copy(e.basePos).addScaledVector(fwd, e.lunge);
  }

  // Update HUD
  updateHud(beatPhase, effectiveRate, inStasis, inApex);

  if (feedbackTimer > 0) {
    feedbackTimer -= realDt;
    if (feedbackTimer <= 0) el.feedback.style.opacity = '0';
  }

  renderer.render(scene, camera);
}

function updateHud(beatPhase, effectiveRate, inStasis, inApex) {
  el.beatFill.style.width = `${(beatPhase * 100).toFixed(1)}%`;
  el.stanceBadge.textContent = STANCES[sim.lockedStance].toUpperCase();
  el.stanzaLabel.textContent = `Stanza ${Math.max(1, sim.currentStanza + 1)} · Beat ${(sim.beatIndex % 8) + 1}/8`;
  el.actionLabel.textContent = `Call: ${sim.activeAction}`;
  el.wheelCenter.textContent = `B${sim.beatIndex}`;

  for (let i = 0; i < 8; i++) {
    const cur = sim.beatIndex % 8;
    pipEls[i].className = 'pip' + (i % 2 === 0 ? ' even' : '') + (i === cur ? ' current' : (i < cur ? ' done' : ''));
  }
  for (let q = 0; q < 4; q++) {
    el.qPaths[q].setAttribute('fill',
      q === sim.activeQuadrant ? 'rgba(212, 180, 124, 0.52)' : 'rgba(40, 44, 52, 0.25)');
  }

  el.valRate.textContent = `${effectiveRate.toFixed(2)}x`;
  el.valStasis.textContent = inStasis ? `${sim.stasisSource} (0.15x)` : (sim.stasisPhase === 'Surging' ? '1.25x SURGE' : (inApex ? 'Apex Aim (0.40x)' : 'Idle'));
  el.valMove.textContent = sim.moveKind;
  el.valEye.textContent = `${sim.curPos.y.toFixed(2)} m`;
  const stageDist = Math.hypot(sim.curPos.x - ANCHOR_POS.x, sim.curPos.z - ANCHOR_POS.z);
  el.valStage.textContent = `${stageDist.toFixed(2)} m`;
  el.valScore.textContent = `${sim.score} · ${sim.combo}x`;
  el.valSurges.textContent = String(sim.surgesCount);

  el.reloadBtn.className = (inStasis && sim.stasisSource === 'Reload') ? 'active' : '';
  el.spellBtn.className = (inStasis && sim.stasisSource === 'Spellcast') ? 'teal-active' : '';

  // Heartbeat sub-pulse HUD
  if (inStasis) {
    el.heartbeatHud.classList.add('visible');
    el.hbTitle.textContent = `${sim.stasisSource.toUpperCase()} · BREATH-HOLD 0.15x`;
    const hbPhase = (sim.heartbeatClock % HEARTBEAT_PERIOD) / HEARTBEAT_PERIOD;
    el.hbCursor.style.left = `${(hbPhase * 100).toFixed(1)}%`;
  } else {
    el.heartbeatHud.classList.remove('visible');
  }

  // Heroic Hold Compass Vignette
  if (sim.returnPhase === 'HeroicHold') {
    el.compassBanner.classList.add('visible');
    const deg = Math.round(Math.atan2(ANCHOR_POS.x - sim.curPos.x, ANCHOR_POS.z - sim.curPos.z) * 180 / Math.PI);
    el.compassInfo.textContent = `${stageDist.toFixed(2)} m · bearing ${deg}°`;
    const vig = Math.min(0.85, 0.25 + 0.55 * beatPhase);
    el.vignette.style.background = `radial-gradient(circle at center, transparent 42%, rgba(20, 36, 38, ${vig.toFixed(2)}) 100%)`;
  } else if (inStasis) {
    el.compassBanner.classList.remove('visible');
    el.vignette.style.background = 'radial-gradient(circle at center, transparent 45%, rgba(16, 48, 52, 0.58) 100%)';
  } else {
    el.compassBanner.classList.remove('visible');
    el.vignette.style.background = 'radial-gradient(circle at center, transparent 55%, rgba(0, 0, 0, 0.0) 100%)';
  }
}

// -----------------------------------------------------------------------------
// Playlist & Beatmap Loading
// -----------------------------------------------------------------------------
async function selectTrack(idx) {
  const track = sim.tracks[idx];
  if (!track) return;
  sim.currentTrack = track;
  sim.trackTime = 0;
  sim.beatIndex = 0;
  sim.lastProcessedBeat = -1;
  sim.currentStanza = -1;
  sim.returnPhase = 'None';
  sim.curPos.copy(ANCHOR_POS);

  // Load real beatmap JSON
  try {
    const r = await fetch(`../../../audio/rhythm/beatmaps/${track.id}.json`);
    if (r.ok) sim.beatmap = await r.json();
    else sim.beatmap = null;
  } catch {
    sim.beatmap = null;
  }

  // Load real WAV audio
  await audio.loadWav(`../../../${track.audio}`);
}

async function init() {
  try {
    const resp = await fetch('../../../audio/rhythm/playlist.json');
    const data = await resp.json();
    sim.tracks = data.tracks || [];
  } catch {
    // Offline fallback track (132 BPM)
    const beats = [];
    for (let i = 0; i < 160; i++) beats.push(i * (60 / 132));
    sim.tracks = [{ id: 'practice', title: 'Practice (132 BPM)', audio: '', duration: 72, beats, performance: [] }];
  }

  el.trackSelect.innerHTML = '';
  sim.tracks.forEach((t, i) => {
    const opt = document.createElement('option');
    opt.value = String(i);
    opt.textContent = t.title;
    el.trackSelect.appendChild(opt);
  });

  if (sim.tracks.length > 0) await selectTrack(0);
  requestAnimationFrame(animate);
}

// -----------------------------------------------------------------------------
// Controls & Events
// -----------------------------------------------------------------------------
function togglePlay() {
  sim.playing = !sim.playing;
  if (sim.playing && sim.returnPhase === 'BlinkedHome') sim.returnPhase = 'None';
  audio.setPlaying(sim.playing, sim.trackTime);
  el.playBtn.innerHTML = sim.playing ? 'Pause <kbd>Space</kbd>' : 'Play <kbd>Space</kbd>';
}

el.playBtn.addEventListener('click', togglePlay);
el.trackSelect.addEventListener('change', (e) => selectTrack(Number(e.target.value)));
el.inversionBtn.addEventListener('click', () => {
  sim.allowInversion = !sim.allowInversion;
  el.inversionBtn.innerHTML = `Inversion: ${sim.allowInversion ? 'ON' : 'OFF'} <kbd>I</kbd>`;
  el.inversionBtn.className = sim.allowInversion ? 'teal-active' : '';
});
el.strikeBtn.addEventListener('click', triggerStrike);
el.reloadBtn.addEventListener('click', () => toggleStasis('Reload'));
el.spellBtn.addEventListener('click', () => toggleStasis('Spellcast'));
el.vaultBtn.addEventListener('click', () => {
  sim.returnPhase = 'None';
  startManeuver((sim.activeQuadrant + 1) % 4, 'Vault');
  showFeedback('SHOULDER VAULT', '#d4b47c');
});
el.somersaultBtn.addEventListener('click', () => {
  sim.returnPhase = 'None';
  startManeuver((sim.activeQuadrant + 2) % 4, 'Somersault');
  showFeedback('AERIAL SOMERSAULT · APEX AIM', '#d4b47c');
});
el.ceaseBtn.addEventListener('click', triggerCeaseCombat);
el.canvas.addEventListener('pointerdown', triggerStrike);

window.addEventListener('keydown', (e) => {
  if (e.repeat) return;
  const k = e.key.toLowerCase();
  if (k === ' ') { e.preventDefault(); togglePlay(); }
  else if (k === 'j') triggerStrike();
  else if (k === 'r') toggleStasis('Reload');
  else if (k === 'e') toggleStasis('Spellcast');
  else if (k === 'v') { sim.returnPhase = 'None'; startManeuver((sim.activeQuadrant + 1) % 4, 'Vault'); showFeedback('SHOULDER VAULT', '#d4b47c'); }
  else if (k === 'f') { sim.returnPhase = 'None'; startManeuver((sim.activeQuadrant + 2) % 4, 'Somersault'); showFeedback('AERIAL SOMERSAULT · APEX AIM', '#d4b47c'); }
  else if (k === 'c') triggerCeaseCombat();
  else if (k === 'i') el.inversionBtn.click();
});

window.addEventListener('resize', () => {
  camera.aspect = window.innerWidth / window.innerHeight;
  camera.updateProjectionMatrix();
  renderer.setSize(window.innerWidth, window.innerHeight);
});

init();
