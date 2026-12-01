import * as THREE from '../../../tools/three_rhythm/node_modules/three/build/three.module.js';

// ============================================================================
// Constants matching native C++ sim.hpp (Vesper Ossuary 2 m corridor contract)
// ============================================================================
const VAULT_SPRING_Y = 2.32;
const HEAD_CEILING_Y = 2.22;
const MIN_SLIDE_EYE_Y = 0.78;
const CORRIDOR_HALF_W = 1.0;
const WALL_MARGIN = 0.14;
const MAX_WALL_BANK = 0.42; // ~24 deg
const PEAK_DILATION = 0.22;
const EMPTY_DILATION = 0.65;
const FOCUS_DRAIN_RATE = 0.42;
const RAMP_THRESHOLD = 0.15;

const ANCHOR_POS = new THREE.Vector3(0.08, 1.62, 2.20);
const ANCHOR_YAW = 0.05;

const ENEMIES = [
  { name: 'Lead Warden', pos: new THREE.Vector3(0.0, 0.0, 0.0), color: 0x7b1d28, accent: 0xc29b58 },
  { name: 'Left Flanker', pos: new THREE.Vector3(-0.58, 0.0, 0.55), color: 0x3b676a, accent: 0xd9d1c2 },
  { name: 'Right Flanker', pos: new THREE.Vector3(0.58, 0.0, 0.50), color: 0x3b676a, accent: 0xd9d1c2 },
];

const MOVE_COLORS = {
  Hold: 0xc29b58,
  SlingshotVault: 0xb8303c,
  AerialRiposte: 0xd8a84e,
  RecoverySlide: 0x6f7a82,
  CrossAisleWallRun: 0x4ca3a8,
  SpinSlash360: 0xe2535e,
  BackflipFire: 0xf0c96b,
  SpiralReturn: 0x7ce0d6,
};

function clamp(v, lo, hi) { return Math.max(lo, Math.min(hi, v)); }
function smoothstep(t) { t = clamp(t, 0, 1); return t * t * (3 - 2 * t); }
function wrapAngle(a) {
  let r = (a + Math.PI) % (2 * Math.PI);
  if (r < 0) r += 2 * Math.PI;
  return r - Math.PI;
}
function bearingTo(from, to, fallback) {
  const dx = to.x - from.x, dz = to.z - from.z;
  return Math.hypot(dx, dz) > 0.001 ? Math.atan2(-dx, -dz) : fallback;
}

// ============================================================================
// Adrenaline Siphon (exact mirror of C++ AdrenalineSiphon in sim.hpp)
// ============================================================================
class AdrenalineSiphon {
  constructor() {
    this.focus = 0.45;
    this.dilationRate = 1.0;
    this.targetRate = 1.0;
    this.ditherIntensity = 0.0;
    this.lowpassHz = 18000;
    this.siphoning = false;
  }
  bank(outcome, accent = 0.5, onBeat = true) {
    if (outcome === 'Miss') {
      this.focus = Math.max(0, this.focus - 0.12);
      return;
    }
    const scale = onBeat ? 1.0 : 0.35;
    let gain = 0.14;
    if (outcome === 'Parry') gain = 0.24 + 0.08 * accent;
    else if (outcome === 'Catch') gain = 0.28 + 0.08 * accent;
    else if (outcome === 'FlankerSteal') gain = 0.20 + 0.06 * accent;
    this.focus = clamp(this.focus + gain * scale, 0, 1);
  }
  step(dtReal, reloading, casting) {
    this.siphoning = reloading || casting;
    if (this.siphoning) {
      this.focus = Math.max(0, this.focus - FOCUS_DRAIN_RATE * dtReal);
      const u = clamp(this.focus / RAMP_THRESHOLD, 0, 1);
      const s = smoothstep(u);
      this.targetRate = EMPTY_DILATION + (PEAK_DILATION - EMPTY_DILATION) * s;
      this.dilationRate += (this.targetRate - this.dilationRate) * (-Math.expm1(-dtReal / 0.07));
    } else {
      this.targetRate = 1.0;
      this.dilationRate += (this.targetRate - this.dilationRate) * (-Math.expm1(-dtReal / 0.12));
    }
    this.dilationRate = clamp(this.dilationRate, PEAK_DILATION, 1.0);
    this.ditherIntensity = clamp((1.0 - this.dilationRate) / (1.0 - PEAK_DILATION), 0, 1);
    this.lowpassHz = 18000 - (18000 - 850) * this.ditherIntensity;
    return dtReal * this.dilationRate;
  }
}

// ============================================================================
// Blood Waltz Motion (exact mirror of C++ BloodWaltzMotion in sim.hpp)
// ============================================================================
class BloodWaltzMotion {
  constructor() {
    this.reset();
  }
  reset() {
    this.active = false;
    this.travelling = false;
    this.returning = false;
    this.lastInverted = false;
    this.chain = 0;
    this.momentum = 0;
    this.move = 'Hold';
    this.targetEnemy = 0;
    this.eyeHeight = ANCHOR_POS.y;
    this.headPos = ANCHOR_POS.clone();
    this.headQuat = new THREE.Quaternion().setFromEuler(new THREE.Euler(0, ANCHOR_YAW, 0, 'YXZ'));
    this.start = ANCHOR_POS.clone();
    this.control = ANCHOR_POS.clone();
    this.landing = ANCHOR_POS.clone();
    this.fromYaw = ANCHOR_YAW;
    this.toYaw = ANCHOR_YAW;
    this.side = 1;
    this.moveDuration = 0.34;
    this.moveElapsed = 0;
    this.returnStartPos = ANCHOR_POS.clone();
    this.returnStartYaw = ANCHOR_YAW;
    this.returnDuration = 1.2;
    this.returnElapsed = 0;
    this.spiralTurns = 0.5;
  }
  clampCorridor(v) {
    const limX = CORRIDOR_HALF_W - WALL_MARGIN;
    v.x = clamp(v.x, -limX, limX);
    v.z = clamp(v.z, -3.6, 3.6);
    return v;
  }
  chooseLanding(move, targetPos) {
    const rad = new THREE.Vector3(this.start.x - targetPos.x, 0, this.start.z - targetPos.z);
    if (rad.lengthSq() < 1e-4) rad.set(0, 0, 1);
    else rad.normalize();

    let radius = 0.88;
    let angles = [1.5 * this.side, -1.5 * this.side, 0.8 * this.side, -0.8 * this.side, 0];
    if (move === 'SlingshotVault') {
      radius = 0.86;
      angles = [2.35 * this.side, -2.35 * this.side, 1.55 * this.side, -1.55 * this.side, 0.9 * this.side, 0];
    } else if (move === 'AerialRiposte') {
      radius = 0.92;
      angles = [1.35 * this.side, -1.35 * this.side, 2.0 * this.side, -2.0 * this.side, 0.6 * this.side, 0];
    } else if (move === 'RecoverySlide') {
      radius = 1.18;
      angles = [0.45 * this.side, -0.45 * this.side, 0, 0.9 * this.side, -0.9 * this.side];
    } else if (move === 'CrossAisleWallRun') {
      radius = 0.85;
      angles = [-1.25 * this.side, 1.25 * this.side, -0.7 * this.side, 0.7 * this.side, 0];
    } else if (move === 'SpinSlash360') {
      radius = 0.84;
      angles = [1.65 * this.side, -1.65 * this.side, 1.0 * this.side, -1.0 * this.side, 0];
    } else if (move === 'BackflipFire') {
      radius = 1.12;
      angles = [0.35 * this.side, -0.35 * this.side, 0, 0.85 * this.side, -0.85 * this.side];
    }

    for (const turn of angles) {
      const rot = rad.clone().applyAxisAngle(new THREE.Vector3(0, 1, 0), turn).multiplyScalar(radius);
      const cand = this.clampCorridor(new THREE.Vector3(targetPos.x + rot.x, this.eyeHeight, targetPos.z + rot.z));
      let clear = true;
      for (const e of ENEMIES) {
        if (Math.hypot(cand.x - e.pos.x, cand.z - e.pos.z) < 0.42) { clear = false; break; }
      }
      if (clear) return cand;
    }
    return this.start.clone();
  }
  triggerBranch(outcome, energy = 0.6, beatPeriodS = 0.45) {
    this.active = true;
    this.returning = false;
    this.start.copy(this.headPos);
    const fwd = new THREE.Vector3(0, 0, -1).applyQuaternion(this.headQuat);
    this.fromYaw = Math.hypot(fwd.x, fwd.z) > 1e-3 ? Math.atan2(-fwd.x, -fwd.z) : this.toYaw;

    if (outcome === 'FlankerSteal') {
      this.move = 'CrossAisleWallRun';
      this.targetEnemy = 1 + (this.chain % 2);
      this.chain += 1;
      this.momentum = Math.min(1, this.momentum + 0.25);
      this.lastInverted = false;
    } else if (outcome === 'Miss') {
      this.move = 'RecoverySlide';
      this.targetEnemy = 0;
      this.chain = 0;
      this.momentum *= 0.35;
      this.lastInverted = false;
    } else if (outcome === 'Parry') {
      this.chain += 1;
      this.momentum = Math.min(1, this.momentum + 0.30);
      this.move = (this.chain >= 2 && this.chain % 2 === 0) ? 'SpinSlash360' : 'SlingshotVault';
      this.targetEnemy = this.chain % ENEMIES.length;
      this.lastInverted = false;
    } else { // Catch
      this.chain += 1;
      this.momentum = Math.min(1, this.momentum + 0.34);
      if (this.chain >= 2 && energy >= 0.62 && !this.lastInverted) {
        this.move = 'BackflipFire';
        this.lastInverted = true;
      } else {
        this.move = 'AerialRiposte';
        this.lastInverted = false;
      }
      this.targetEnemy = this.chain % ENEMIES.length;
    }

    this.side = (this.chain % 2 === 0) ? 1 : -1;
    const targetPos = ENEMIES[this.targetEnemy].pos;
    this.landing = this.chooseLanding(this.move, targetPos);
    this.control.copy(this.start).add(this.landing).multiplyScalar(0.5);

    if (this.move === 'CrossAisleWallRun') {
      const wallSign = this.start.x >= 0 ? 1 : -1;
      this.control.x = wallSign * (CORRIDOR_HALF_W - WALL_MARGIN);
      this.clampCorridor(this.control);
      this.side = wallSign;
    } else if (this.move === 'SlingshotVault' || this.move === 'SpinSlash360') {
      const chord = this.landing.clone().sub(this.start);
      const perp = new THREE.Vector3(-chord.z * this.side, 0, chord.x * this.side);
      if (perp.lengthSq() > 1e-4) perp.normalize();
      else perp.set(this.side, 0, 0);
      this.control.addScaledVector(perp, 0.38);
      this.clampCorridor(this.control);
    }

    this.toYaw = bearingTo(this.landing, targetPos, this.fromYaw);
    this.moveDuration = clamp(0.72 * beatPeriodS, 0.24, 0.48);
    this.moveElapsed = 0;
    this.travelling = true;
    return this.move;
  }
  ceaseCombat() {
    if (!this.active || this.returning) return;
    this.returnStartPos.copy(this.headPos);
    const fwd = new THREE.Vector3(0, 0, -1).applyQuaternion(this.headQuat);
    this.returnStartYaw = Math.hypot(fwd.x, fwd.z) > 1e-3 ? Math.atan2(-fwd.x, -fwd.z) : ANCHOR_YAW;
    const dist = Math.hypot(this.returnStartPos.x - ANCHOR_POS.x, this.returnStartPos.z - ANCHOR_POS.z);
    this.returnDuration = clamp(0.90 + 0.35 * this.momentum + 0.18 * dist, 0.90, 1.55);
    this.spiralTurns = 0.30 + 0.35 * this.momentum;
    this.returnElapsed = 0;
    this.returning = true;
    this.travelling = true;
    this.move = 'SpiralReturn';
  }
  step(dtWorld, dtReal) {
    if (!this.active) return;
    if (this.returning) {
      this.returnElapsed += dtReal;
      const u = clamp(this.returnElapsed / this.returnDuration, 0, 1);
      const s = smoothstep(u);
      if (u >= 1) {
        this.headPos.copy(ANCHOR_POS);
        this.headQuat.setFromEuler(new THREE.Euler(0, ANCHOR_YAW, 0, 'YXZ'));
        this.active = false;
        this.returning = false;
        this.travelling = false;
        this.chain = 0;
        this.momentum = 0;
        this.move = 'Hold';
        return;
      }
      const rx = this.returnStartPos.x - ANCHOR_POS.x;
      const rz = this.returnStartPos.z - ANCHOR_POS.z;
      const r0 = Math.hypot(rx, rz);
      const theta0 = r0 > 1e-4 ? Math.atan2(rz, rx) : 0;
      const theta = theta0 + (2 * Math.PI * this.spiralTurns) * (1 - (1 - u) * (1 - u));
      const r = r0 * (1 - s);
      this.headPos.set(
        ANCHOR_POS.x + r * Math.cos(theta),
        this.returnStartPos.y + (ANCHOR_POS.y - this.returnStartPos.y) * s,
        ANCHOR_POS.z + r * Math.sin(theta)
      );
      this.clampCorridor(this.headPos);
      this.headPos.y = clamp(this.headPos.y, MIN_SLIDE_EYE_Y, HEAD_CEILING_Y);
      const yaw = this.returnStartYaw + wrapAngle(ANCHOR_YAW - this.returnStartYaw) * s;
      const qYaw = new THREE.Quaternion().setFromEuler(new THREE.Euler(0, yaw, 0, 'YXZ'));
      const qAnchor = new THREE.Quaternion().setFromEuler(new THREE.Euler(0, ANCHOR_YAW, 0, 'YXZ'));
      this.headQuat.copy(qYaw).slerp(qAnchor, s);
      return;
    }
    if (!this.travelling) return;
    this.moveElapsed += dtWorld;
    const t = clamp(this.moveElapsed / this.moveDuration, 0, 1);
    const s = smoothstep(t);
    const u = 1 - s;
    this.headPos.set(
      u * u * this.start.x + 2 * u * s * this.control.x + s * s * this.landing.x,
      this.eyeHeight,
      u * u * this.start.z + 2 * u * s * this.control.z + s * s * this.landing.z
    );
    this.clampCorridor(this.headPos);

    const maxLift = Math.max(0, HEAD_CEILING_Y - this.eyeHeight);
    let yOff = 0;
    let yaw = this.fromYaw + wrapAngle(this.toYaw - this.fromYaw) * s;
    const spin = new THREE.Quaternion();

    if (this.move === 'SlingshotVault') {
      yOff = Math.min(maxLift, 0.30) * Math.sin(Math.PI * t);
      spin.setFromAxisAngle(new THREE.Vector3(0, 0, -this.side), 0.24 * Math.sin(Math.PI * t));
    } else if (this.move === 'AerialRiposte') {
      yOff = Math.min(maxLift, 0.36) * Math.sin(Math.PI * t);
      spin.setFromAxisAngle(new THREE.Vector3(1, 0, 0), 0.18 * Math.sin(Math.PI * t));
    } else if (this.move === 'RecoverySlide') {
      yOff = -Math.min(this.eyeHeight - MIN_SLIDE_EYE_Y, 0.42) * Math.sin(Math.PI * t);
      spin.setFromAxisAngle(new THREE.Vector3(0, 0, this.side), 0.16 * Math.sin(Math.PI * t));
    } else if (this.move === 'CrossAisleWallRun') {
      yOff = Math.min(maxLift, 0.32) * Math.sin(Math.PI * t);
      spin.setFromAxisAngle(new THREE.Vector3(0, 0, this.side), MAX_WALL_BANK * Math.sin(Math.PI * t));
    } else if (this.move === 'SpinSlash360') {
      yOff = Math.min(maxLift, 0.16) * Math.sin(Math.PI * t);
      yaw = this.fromYaw + (wrapAngle(this.toYaw - this.fromYaw) + 2 * Math.PI * this.side) * s;
    } else if (this.move === 'BackflipFire') {
      yOff = Math.min(maxLift, 0.38) * Math.sin(Math.PI * t);
      if (t > 0 && t < 1) spin.setFromAxisAngle(new THREE.Vector3(1, 0, 0), 2 * Math.PI * s);
    }

    this.headPos.y = clamp(this.eyeHeight + yOff, MIN_SLIDE_EYE_Y, HEAD_CEILING_Y);
    const qYaw = new THREE.Quaternion().setFromEuler(new THREE.Euler(0, yaw, 0, 'YXZ'));
    this.headQuat.copy(qYaw).multiply(spin).normalize();

    if (t >= 1) {
      this.travelling = false;
      this.headPos.y = this.eyeHeight;
      this.headQuat.setFromEuler(new THREE.Euler(0, this.toYaw, 0, 'YXZ'));
    }
  }
}

// ============================================================================
// Web Audio Engine (Real WAV + playbackRate + Lowpass + Focus-Drain Cue + Fallback)
// ============================================================================
class WaltzAudio {
  constructor() {
    this.ctx = null;
    this.buffer = null;
    this.source = null;
    this.lowpass = null;
    this.masterGain = null;
    this.siphonOsc = null;
    this.siphonGain = null;
    this.playing = false;
    this.usingFallback = false;
    this.trackTime = 0;
    this.lastRate = 1.0;
    this.modeLabel = 'Idle';
  }
  ensureCtx() {
    if (!this.ctx) {
      this.ctx = new (window.AudioContext || window.webkitAudioContext)();
      this.lowpass = this.ctx.createBiquadFilter();
      this.lowpass.type = 'lowpass';
      this.lowpass.frequency.value = 18000;
      this.masterGain = this.ctx.createGain();
      this.masterGain.gain.value = 0.65;
      this.lowpass.connect(this.masterGain);
      this.masterGain.connect(this.ctx.destination);

      // Focus-drain subtle harmonic cue
      this.siphonOsc = this.ctx.createOscillator();
      this.siphonOsc.type = 'triangle';
      this.siphonOsc.frequency.value = 110;
      this.siphonGain = this.ctx.createGain();
      this.siphonGain.gain.value = 0.0;
      this.siphonOsc.connect(this.siphonGain);
      this.siphonGain.connect(this.ctx.destination);
      this.siphonOsc.start();
    }
    if (this.ctx.state === 'suspended') this.ctx.resume();
  }
  async loadTrack(url) {
    this.stop();
    this.buffer = null;
    this.usingFallback = false;
    try {
      this.ensureCtx();
      const resp = await fetch(url);
      if (!resp.ok) throw new Error(`HTTP ${resp.status}`);
      const arr = await resp.arrayBuffer();
      this.buffer = await this.ctx.decodeAudioData(arr);
      this.modeLabel = 'Real WAV';
    } catch {
      this.usingFallback = true;
      this.modeLabel = 'Procedural Fallback';
    }
  }
  start(offsetSec = 0) {
    this.ensureCtx();
    this.stopSource();
    this.trackTime = offsetSec;
    this.playing = true;
    if (this.buffer && !this.usingFallback) {
      const src = this.ctx.createBufferSource();
      src.buffer = this.buffer;
      src.loop = true;
      src.playbackRate.value = this.lastRate;
      src.connect(this.lowpass);
      src.start(0, offsetSec % this.buffer.duration);
      this.source = src;
    } else {
      this.usingFallback = true;
      this.modeLabel = 'Procedural Fallback';
    }
  }
  stopSource() {
    if (this.source) {
      try { this.source.stop(); } catch {}
      this.source.disconnect();
      this.source = null;
    }
  }
  stop() {
    this.stopSource();
    this.playing = false;
    if (this.siphonGain && this.ctx) {
      this.siphonGain.gain.setTargetAtTime(0, this.ctx.currentTime, 0.05);
    }
  }
  updateDilation(rate, lowpassHz, ditherIntensity, focus) {
    this.lastRate = rate;
    if (!this.ctx) return;
    const now = this.ctx.currentTime;
    if (this.source) {
      this.source.playbackRate.setTargetAtTime(rate, now, 0.03);
    }
    if (this.lowpass) {
      this.lowpass.frequency.setTargetAtTime(lowpassHz, now, 0.04);
    }
    if (this.siphonGain && this.siphonOsc) {
      const targetVol = this.playing ? ditherIntensity * 0.08 : 0.0;
      this.siphonGain.gain.setTargetAtTime(targetVol, now, 0.05);
      // Pitch bends subtly downward as focus empties toward the 0.65x soft floor
      this.siphonOsc.frequency.setTargetAtTime(86 + focus * 68, now, 0.05);
    }
  }
  triggerBeatPulse(accent, isFlank) {
    if (!this.ctx || !this.usingFallback || !this.playing) return;
    const now = this.ctx.currentTime;
    const osc = this.ctx.createOscillator();
    const g = this.ctx.createGain();
    osc.type = isFlank ? 'sawtooth' : 'sine';
    const f0 = isFlank ? 240 : (accent > 0.6 ? 130 : 88);
    osc.frequency.setValueAtTime(f0 * this.lastRate, now);
    osc.frequency.exponentialRampToValueAtTime(42 * this.lastRate, now + 0.14);
    g.gain.setValueAtTime(0.18 + 0.12 * accent, now);
    g.gain.exponentialRampToValueAtTime(0.001, now + 0.16);
    osc.connect(g);
    g.connect(this.lowpass);
    osc.start(now);
    osc.stop(now + 0.17);
  }
  triggerActionCue(outcome) {
    if (!this.ctx) return;
    const now = this.ctx.currentTime;
    const osc = this.ctx.createOscillator();
    const g = this.ctx.createGain();
    osc.type = outcome === 'Miss' ? 'sawtooth' : 'triangle';
    const freqs = { Parry: [520, 880], Catch: [640, 1040], FlankerSteal: [420, 740], Miss: [190, 95] };
    const [f0, f1] = freqs[outcome] || [400, 600];
    osc.frequency.setValueAtTime(f0, now);
    osc.frequency.exponentialRampToValueAtTime(f1, now + 0.11);
    g.gain.setValueAtTime(0.12, now);
    g.gain.exponentialRampToValueAtTime(0.001, now + 0.13);
    osc.connect(g);
    g.connect(this.ctx.destination);
    osc.start(now);
    osc.stop(now + 0.14);
  }
}

// ============================================================================
// Radial PSX-Dither Focus Ring Overlay (4x4 Bayer Matrix)
// ============================================================================
const BAYER4 = [
  0, 8, 2, 10,
  12, 4, 14, 6,
  3, 11, 1, 9,
  15, 7, 13, 5,
];

function drawDitherRing(ctx, w, h, intensity, focus, casting) {
  ctx.clearRect(0, 0, w, h);
  if (intensity < 0.02) return;
  const cx = w * 0.5, cy = h * 0.5;
  const maxR = Math.hypot(cx, cy);
  const innerR = maxR * (0.42 + 0.18 * (1 - intensity));
  const step = 4; // chunky PSX pixel grid

  const img = ctx.createImageData(w, h);
  const data = img.data;
  const rCol = casting ? 76 : 196;
  const gCol = casting ? 196 : 52;
  const bCol = casting ? 198 : 68;

  for (let y = 0; y < h; y += step) {
    const by = ((y / step) | 0) & 3;
    for (let x = 0; x < w; x += step) {
      const dist = Math.hypot(x - cx, y - cy);
      if (dist < innerR) continue;
      const band = clamp((dist - innerR) / (maxR - innerR), 0, 1);
      const density = band * band * intensity * 0.88;
      const bx = ((x / step) | 0) & 3;
      const thresh = (BAYER4[by * 4 + bx] + 0.5) / 16.0;
      if (density > thresh) {
        for (let dy = 0; dy < step && y + dy < h; ++dy) {
          for (let dx = 0; dx < step && x + dx < w; ++dx) {
            const idx = ((y + dy) * w + (x + dx)) * 4;
            data[idx] = rCol;
            data[idx + 1] = gCol;
            data[idx + 2] = bCol;
            data[idx + 3] = Math.round(185 * intensity);
          }
        }
      }
    }
  }
  ctx.putImageData(img, 0, 0);

  // Crisp inner brass focus arc showing remaining Focus (0..1)
  const ringR = Math.min(w, h) * 0.36;
  ctx.save();
  ctx.strokeStyle = focus > RAMP_THRESHOLD ? 'rgba(216,168,78,0.85)' : 'rgba(224,96,96,0.9)';
  ctx.lineWidth = 3;
  ctx.beginPath();
  ctx.arc(cx, cy, ringR, -Math.PI * 0.5, -Math.PI * 0.5 + Math.PI * 2 * focus);
  ctx.stroke();
  ctx.restore();
}

// ============================================================================
// Three.js Scene Setup (2 m Dungeon Corridor + 3-Enemy Cluster + STAGE Anchor)
// ============================================================================
export async function bootBloodWaltz() {
  const canvas = document.getElementById('viewport');
  const ditherCanvas = document.getElementById('dither-overlay');
  const ditherCtx = ditherCanvas.getContext('2d');

  const renderer = new THREE.WebGLRenderer({ canvas, antialias: true });
  renderer.setPixelRatio(Math.min(window.devicePixelRatio, 2));

  const scene = new THREE.Scene();
  scene.background = new THREE.Color(0x121417);
  scene.fog = new THREE.FogExp2(0x121417, 0.085);

  const camera = new THREE.PerspectiveCamera(68, 16 / 9, 0.05, 40);

  // Infirmary lighting: cool teal fill + warm candlelight sconces
  scene.add(new THREE.HemisphereLight(0x6e8b91, 0x261a18, 0.85));
  const candleA = new THREE.PointLight(0xffb46e, 5.0, 9.0, 1.6);
  candleA.position.set(-0.82, 1.95, 1.4);
  scene.add(candleA);
  const candleB = new THREE.PointLight(0xffb46e, 5.0, 9.0, 1.6);
  candleB.position.set(0.82, 1.95, -0.8);
  scene.add(candleB);

  // 2 m Dungeon Corridor (x in [-1, 1], z in [-4.5, 4.5], vault spring at y=2.32 m)
  const stoneMat = new THREE.MeshStandardMaterial({ color: 0x2a2d30, roughness: 0.92, metalness: 0.08 });
  const wallMat = new THREE.MeshStandardMaterial({ color: 0x232629, roughness: 0.9, metalness: 0.1 });
  const brassMat = new THREE.MeshStandardMaterial({ color: 0xb89352, roughness: 0.45, metalness: 0.72 });

  const floor = new THREE.Mesh(new THREE.PlaneGeometry(2.0, 9.0), stoneMat);
  floor.rotation.x = -Math.PI / 2;
  scene.add(floor);

  const grid = new THREE.GridHelper(9.0, 18, 0x565047, 0x2f3338);
  grid.position.y = 0.004;
  grid.scale.x = 2.0 / 9.0;
  scene.add(grid);

  const wallGeo = new THREE.PlaneGeometry(9.0, VAULT_SPRING_Y);
  const leftWall = new THREE.Mesh(wallGeo, wallMat);
  leftWall.position.set(-1.0, VAULT_SPRING_Y / 2, 0);
  leftWall.rotation.y = Math.PI / 2;
  scene.add(leftWall);

  const rightWall = new THREE.Mesh(wallGeo, wallMat);
  rightWall.position.set(1.0, VAULT_SPRING_Y / 2, 0);
  rightWall.rotation.y = -Math.PI / 2;
  scene.add(rightWall);

  // Gothic vault ribs & 2.32 m clearance line
  for (let z = -4; z <= 4; z += 2) {
    const rib = new THREE.Mesh(new THREE.TorusGeometry(1.0, 0.045, 6, 16, Math.PI), stoneMat);
    rib.position.set(0, VAULT_SPRING_Y, z);
    scene.add(rib);
    for (const sx of [-0.96, 0.96]) {
      const pilaster = new THREE.Mesh(new THREE.BoxGeometry(0.08, VAULT_SPRING_Y, 0.12), stoneMat);
      pilaster.position.set(sx, VAULT_SPRING_Y / 2, z);
      scene.add(pilaster);
    }
  }
  const ceilingLineMat = new THREE.LineBasicMaterial({ color: 0xb89352, transparent: true, opacity: 0.35 });
  for (const sx of [-0.98, 0.98]) {
    const pts = [new THREE.Vector3(sx, VAULT_SPRING_Y, -4.5), new THREE.Vector3(sx, VAULT_SPRING_Y, 4.5)];
    scene.add(new THREE.Line(new THREE.BufferGeometry().setFromPoints(pts), ceilingLineMat));
  }

  // Visible STAGE Playspace Origin Anchor (clearWalkingRoom footprint + center beacon)
  const stageGroup = new THREE.Group();
  const stageW = 1.56, stageD = 2.16;
  const stageOutline = new THREE.LineLoop(
    new THREE.BufferGeometry().setFromPoints([
      new THREE.Vector3(-stageW / 2, 0.015, -stageD / 2),
      new THREE.Vector3(stageW / 2, 0.015, -stageD / 2),
      new THREE.Vector3(stageW / 2, 0.015, stageD / 2),
      new THREE.Vector3(-stageW / 2, 0.015, stageD / 2),
    ]),
    new THREE.LineBasicMaterial({ color: 0x5ed6cf })
  );
  stageOutline.position.set(ANCHOR_POS.x, 0, ANCHOR_POS.z);
  stageGroup.add(stageOutline);

  const anchorRing = new THREE.Mesh(
    new THREE.RingGeometry(0.14, 0.19, 24),
    new THREE.MeshBasicMaterial({ color: 0x7ce0d6, side: THREE.DoubleSide })
  );
  anchorRing.rotation.x = -Math.PI / 2;
  anchorRing.position.set(ANCHOR_POS.x, 0.018, ANCHOR_POS.z);
  stageGroup.add(anchorRing);

  const anchorPillar = new THREE.Mesh(
    new THREE.CylinderGeometry(0.012, 0.012, ANCHOR_POS.y, 8),
    new THREE.MeshBasicMaterial({ color: 0x7ce0d6, transparent: true, opacity: 0.45 })
  );
  anchorPillar.position.set(ANCHOR_POS.x, ANCHOR_POS.y / 2, ANCHOR_POS.z);
  stageGroup.add(anchorPillar);
  scene.add(stageGroup);

  // Tether line from player head down to STAGE anchor
  const tetherPts = [ANCHOR_POS.clone(), ANCHOR_POS.clone()];
  const tetherGeo = new THREE.BufferGeometry().setFromPoints(tetherPts);
  const tetherLine = new THREE.Line(
    tetherGeo,
    new THREE.LineBasicMaterial({ color: 0x7ce0d6, transparent: true, opacity: 0.7 })
  );
  scene.add(tetherLine);

  // 3-Enemy Cluster (Lead Warden + 2 Flankers)
  const enemyMeshes = ENEMIES.map((e, idx) => {
    const g = new THREE.Group();
    const torso = new THREE.Mesh(
      new THREE.CylinderGeometry(0.17, 0.24, 1.32, 8),
      new THREE.MeshStandardMaterial({ color: e.color, roughness: 0.75 })
    );
    torso.position.y = 0.66;
    g.add(torso);
    const head = new THREE.Mesh(
      new THREE.OctahedronGeometry(0.16, 1),
      new THREE.MeshStandardMaterial({ color: e.accent, roughness: 0.6 })
    );
    head.position.y = 1.48;
    g.add(head);
    const ring = new THREE.Mesh(
      new THREE.RingGeometry(0.32, 0.38, 24),
      new THREE.MeshBasicMaterial({ color: idx === 0 ? 0xc29b58 : 0x5ed6cf, side: THREE.DoubleSide })
    );
    ring.rotation.x = -Math.PI / 2;
    ring.position.y = 0.02;
    g.add(ring);
    g.position.copy(e.pos);
    scene.add(g);
    return { group: g, ring, head };
  });

  // Player Rig (visible in 3rd-person, plus head-relative blade & rune-casting hand in 1st-person)
  const playerRig = new THREE.Group();
  const headMarker = new THREE.Mesh(
    new THREE.SphereGeometry(0.11, 10, 10),
    new THREE.MeshStandardMaterial({ color: 0xdfd7c7, emissive: 0x3b2a20 })
  );
  playerRig.add(headMarker);

  // Right-hand blade (rigidly head-relative -> demonstrates frameChange() invariance)
  const bladeGroup = new THREE.Group();
  bladeGroup.position.set(0.24, -0.25, -0.42);
  const bladeMesh = new THREE.Mesh(new THREE.BoxGeometry(0.03, 0.04, 0.68), brassMat);
  bladeMesh.position.z = -0.34;
  bladeGroup.add(bladeMesh);
  playerRig.add(bladeGroup);

  // Left-hand rune-casting palm
  const runeHand = new THREE.Mesh(
    new THREE.OctahedronGeometry(0.06, 0),
    new THREE.MeshStandardMaterial({ color: 0x5ed6cf, emissive: 0x1a5a5c, emissiveIntensity: 0.4 })
  );
  runeHand.position.set(-0.24, -0.22, -0.38);
  playerRig.add(runeHand);
  scene.add(playerRig);

  // Kinetic Trail Ribbon
  const MAX_TRAIL = 140;
  const trailPositions = new Float32Array(MAX_TRAIL * 3);
  const trailGeo = new THREE.BufferGeometry();
  trailGeo.setAttribute('position', new THREE.BufferAttribute(trailPositions, 3));
  const trailMat = new THREE.LineBasicMaterial({ color: 0xc29b58 });
  const trailLine = new THREE.Line(trailGeo, trailMat);
  scene.add(trailLine);
  let trailCount = 0;

  function pushTrail(p, colorHex) {
    if (trailCount < MAX_TRAIL) {
      trailPositions[trailCount * 3] = p.x;
      trailPositions[trailCount * 3 + 1] = p.y;
      trailPositions[trailCount * 3 + 2] = p.z;
      trailCount++;
    } else {
      trailPositions.copyWithin(0, 3);
      trailPositions[(MAX_TRAIL - 1) * 3] = p.x;
      trailPositions[(MAX_TRAIL - 1) * 3 + 1] = p.y;
      trailPositions[(MAX_TRAIL - 1) * 3 + 2] = p.z;
    }
    trailGeo.setDrawRange(0, trailCount);
    trailGeo.attributes.position.needsUpdate = true;
    trailMat.color.setHex(colorHex);
  }

  // ==========================================================================
  // Load real playlist.json + beatmaps/*.json
  // ==========================================================================
  const siphon = new AdrenalineSiphon();
  const motion = new BloodWaltzMotion();
  const audio = new WaltzAudio();

  let playlist = [];
  let beatmapNotes = [];
  let trackDuration = 96;
  let trackTime = 0;
  let lastBeatIdx = -1;
  let thirdPerson = false;
  let autoDemo = true;
  let reloading = false;
  let casting = false;

  const ui = {
    trackSel: document.getElementById('track-select'),
    playBtn: document.getElementById('btn-play'),
    autoBtn: document.getElementById('btn-auto'),
    camBtn: document.getElementById('btn-cam'),
    reloadBtn: document.getElementById('btn-reload'),
    castBtn: document.getElementById('btn-cast'),
    returnBtn: document.getElementById('btn-return'),
    focusBar: document.getElementById('focus-bar'),
    focusVal: document.getElementById('focus-val'),
    rateVal: document.getElementById('rate-val'),
    moveVal: document.getElementById('move-val'),
    chainVal: document.getElementById('chain-val'),
    clearanceVal: document.getElementById('clearance-val'),
    anchorVal: document.getElementById('anchor-val'),
    beatFill: document.getElementById('beat-fill'),
    audioMode: document.getElementById('audio-mode'),
    beatAction: document.getElementById('beat-action'),
  };

  async function selectTrack(idx) {
    const tr = playlist[idx];
    if (!tr) return;
    trackDuration = tr.duration || 96;
    trackTime = 0;
    lastBeatIdx = -1;
    try {
      const bmResp = await fetch(`../../../audio/rhythm/beatmaps/${tr.id}.json`);
      if (!bmResp.ok) throw new Error('no beatmap');
      const bm = await bmResp.json();
      beatmapNotes = bm.notes || [];
    } catch {
      beatmapNotes = (tr.beats || []).map((t, i) => ({
        beat: i, time_s: t, energy: 0.65, accent: (i % 4 === 0) ? 0.85 : 0.4,
        mixed: { action: i % 2 === 0 ? 'block' : 'rest' },
      }));
    }
    await audio.loadTrack(`../../../${tr.audio}`);
    ui.audioMode.textContent = audio.modeLabel;
    if (audio.playing) audio.start(0);
  }

  try {
    const resp = await fetch('../../../audio/rhythm/playlist.json');
    const data = await resp.json();
    playlist = data.tracks || [];
  } catch {
    playlist = [{ id: 'practice', title: 'Practice (133 BPM)', audio: '', duration: 96, beats: Array.from({ length: 200 }, (_, i) => i * 0.45) }];
  }

  playlist.forEach((tr, i) => {
    const opt = document.createElement('option');
    opt.value = String(i);
    opt.textContent = tr.title;
    ui.trackSel.appendChild(opt);
  });
  await selectTrack(0);

  function currentBeatInfo() {
    if (!beatmapNotes.length) return { idx: 0, period: 0.45, phase: 0, energy: 0.6, accent: 0.5, action: 'slash' };
    let lo = 0, hi = beatmapNotes.length - 1;
    while (lo < hi) {
      const mid = (lo + hi + 1) >> 1;
      if (beatmapNotes[mid].time_s <= trackTime) lo = mid;
      else hi = mid - 1;
    }
    const cur = beatmapNotes[lo];
    const nxt = beatmapNotes[Math.min(lo + 1, beatmapNotes.length - 1)];
    const period = Math.max(0.25, (nxt.time_s - cur.time_s) || 0.45);
    const phase = clamp((trackTime - cur.time_s) / period, 0, 1);
    return {
      idx: lo,
      period,
      phase,
      energy: cur.energy ?? 0.6,
      accent: cur.accent ?? 0.5,
      action: cur.mixed?.action || 'rest',
    };
  }

  function triggerOutcome(outcome) {
    const b = currentBeatInfo();
    const onBeat = b.phase <= 0.28 || b.phase >= 0.72;
    siphon.bank(outcome, b.accent, onBeat);
    motion.triggerBranch(outcome, b.energy, b.period);
    audio.triggerActionCue(outcome);
  }

  // UI Event Bindings
  ui.trackSel.addEventListener('change', () => selectTrack(Number(ui.trackSel.value)));
  ui.playBtn.addEventListener('click', () => {
    if (audio.playing) {
      audio.stop();
      ui.playBtn.textContent = 'Play';
    } else {
      audio.start(trackTime);
      ui.playBtn.textContent = 'Pause';
    }
    ui.audioMode.textContent = audio.modeLabel;
  });
  ui.autoBtn.addEventListener('click', () => {
    autoDemo = !autoDemo;
    ui.autoBtn.textContent = autoDemo ? 'Auto-Waltz: ON' : 'Auto-Waltz: OFF';
  });
  ui.camBtn.addEventListener('click', () => {
    thirdPerson = !thirdPerson;
    ui.camBtn.textContent = thirdPerson ? 'View: 3rd-Person' : 'View: 1st-Person VR';
  });
  document.getElementById('btn-parry').addEventListener('click', () => triggerOutcome('Parry'));
  document.getElementById('btn-catch').addEventListener('click', () => triggerOutcome('Catch'));
  document.getElementById('btn-miss').addEventListener('click', () => triggerOutcome('Miss'));
  document.getElementById('btn-flank').addEventListener('click', () => triggerOutcome('FlankerSteal'));
  ui.reloadBtn.addEventListener('click', () => {
    reloading = !reloading;
    if (reloading) casting = false;
    ui.reloadBtn.classList.toggle('active', reloading);
    ui.castBtn.classList.remove('active');
  });
  ui.castBtn.addEventListener('click', () => {
    casting = !casting;
    if (casting) reloading = false;
    ui.castBtn.classList.toggle('active', casting);
    ui.reloadBtn.classList.remove('active');
  });
  ui.returnBtn.addEventListener('click', () => {
    reloading = false; casting = false;
    ui.reloadBtn.classList.remove('active');
    ui.castBtn.classList.remove('active');
    motion.ceaseCombat();
  });

  window.addEventListener('keydown', (e) => {
    const k = e.key.toLowerCase();
    if (k === 'j') triggerOutcome('Parry');
    else if (k === 'k') triggerOutcome('Catch');
    else if (k === 'l') triggerOutcome('Miss');
    else if (k === 'f') triggerOutcome('FlankerSteal');
    else if (k === 'r') ui.reloadBtn.click();
    else if (k === 'c') ui.castBtn.click();
    else if (k === 'x') ui.returnBtn.click();
    else if (k === 'v') ui.camBtn.click();
    else if (k === ' ') { e.preventDefault(); ui.playBtn.click(); }
  });

  function resize() {
    const rect = canvas.getBoundingClientRect();
    const w = Math.max(320, rect.width | 0);
    const h = Math.max(240, rect.height | 0);
    renderer.setSize(w, h, false);
    ditherCanvas.width = w;
    ditherCanvas.height = h;
    camera.aspect = w / h;
    camera.updateProjectionMatrix();
  }
  window.addEventListener('resize', resize);
  resize();

  // Main Animation Loop
  let lastNow = performance.now();
  const autoCycle = ['Parry', 'Parry', 'Catch', 'FlankerSteal', 'Catch', 'Miss'];
  let autoIdx = 0;

  function tick(now) {
    requestAnimationFrame(tick);
    const dtReal = Math.min(0.05, (now - lastNow) / 1000);
    lastNow = now;

    const dtWorld = siphon.step(dtReal, reloading, casting);
    audio.updateDilation(siphon.dilationRate, siphon.lowpassHz, siphon.ditherIntensity, siphon.focus);

    if (audio.playing || autoDemo) {
      trackTime = (trackTime + dtWorld) % trackDuration;
    }

    const b = currentBeatInfo();
    if (b.idx !== lastBeatIdx) {
      lastBeatIdx = b.idx;
      const isFlank = (b.idx % 4 === 2 && (b.energy + 0.55 * b.accent) >= 0.77);
      audio.triggerBeatPulse(b.accent, isFlank);
      if (autoDemo && !motion.returning && b.idx % 2 === 0) {
        const nextOut = isFlank ? 'FlankerSteal' : autoCycle[autoIdx++ % autoCycle.length];
        triggerOutcome(nextOut);
      }
    }

    motion.step(dtWorld, dtReal);

    // Update player rig & camera
    playerRig.position.copy(motion.headPos);
    playerRig.quaternion.copy(motion.headQuat);
    headMarker.visible = thirdPerson;
    runeHand.material.emissiveIntensity = casting ? 1.8 : 0.35;

    if (thirdPerson) {
      camera.position.set(0.0, 3.0, 4.1);
      camera.lookAt(0.0, 1.0, 0.7);
    } else {
      camera.position.copy(motion.headPos);
      camera.quaternion.copy(motion.headQuat);
    }

    // Update enemies highlight
    enemyMeshes.forEach((em, idx) => {
      const targeted = motion.active && motion.targetEnemy === idx;
      em.ring.scale.setScalar(targeted ? 1.18 + 0.12 * Math.sin(now * 0.015) : 1.0);
      em.ring.material.color.setHex(targeted ? 0xe2535e : (idx === 0 ? 0xc29b58 : 0x5ed6cf));
    });

    // Update tether line to STAGE anchor
    const posArr = tetherGeo.attributes.position.array;
    posArr[0] = ANCHOR_POS.x; posArr[1] = 0.03; posArr[2] = ANCHOR_POS.z;
    posArr[3] = motion.headPos.x; posArr[4] = motion.headPos.y - 0.15; posArr[5] = motion.headPos.z;
    tetherGeo.attributes.position.needsUpdate = true;

    if (motion.travelling) {
      pushTrail(motion.headPos, MOVE_COLORS[motion.move] || 0xc29b58);
    }

    renderer.render(scene, camera);
    drawDitherRing(ditherCtx, ditherCanvas.width, ditherCanvas.height, siphon.ditherIntensity, siphon.focus, casting);

    // Update HUD readouts
    ui.focusBar.style.width = `${Math.round(siphon.focus * 100)}%`;
    ui.focusVal.textContent = `${Math.round(siphon.focus * 100)}%`;
    ui.rateVal.textContent = `${siphon.dilationRate.toFixed(2)}x${siphon.siphoning && siphon.focus <= 0.001 ? ' (soft floor)' : ''}`;
    ui.moveVal.textContent = motion.move;
    ui.chainVal.textContent = String(motion.chain);
    ui.clearanceVal.textContent = `Y ${motion.headPos.y.toFixed(2)}m / 2.22m · |X| ${Math.abs(motion.headPos.x).toFixed(2)}m / 0.86m`;
    const distAnchor = motion.headPos.distanceTo(ANCHOR_POS);
    ui.anchorVal.textContent = `${distAnchor.toFixed(3)} m${!motion.active ? ' (STAGE Grounded)' : ''}`;
    ui.beatFill.style.width = `${Math.round((1 - b.phase) * 100)}%`;
    ui.beatAction.textContent = `Beat ${b.idx} · ${b.action.toUpperCase()} · E=${b.energy.toFixed(2)}`;
  }

  requestAnimationFrame(tick);
}
