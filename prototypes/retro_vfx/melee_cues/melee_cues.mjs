/**
 * melee_cues.mjs — Animated Sega Saturn / Dreamcast / PSX Directional Melee Cues & Weapon Trails.
 *
 * Preserves Vesper Ossuary's exact 100 BPM (0.6 s beat, 2-beat wind-up) combat definitions from:
 *   - effects/README.md
 *   - effects/combat.json
 *   - native/melee_cue.hpp
 *   - native/combat_fx.hpp
 */

import * as THREE from '../../../tools/three_rhythm/node_modules/three/build/three.module.js';

export const BPM = 100;
export const BEAT_SECONDS = 60 / BPM; // 0.6 s
export const WINDUP_BEATS = 2;

export const MELEE_CUE_KINDS = Object.freeze([
  'block_rail',
  'dodge_arrows',
  'cut_ribbon',
  'thrust_arches',
  'edge_slash',
  'parry_arc',
]);

// Exact Vesper Ossuary palette anchors (native/melee_cue.hpp & native/combat_fx.hpp)
export const PALETTE = Object.freeze({
  amber: 0xd19447,
  amberHot: 0xfad68a,
  oxblood: 0x7a241a,
  ice: 0xaed1c7,
  iceHot: 0xebf5eb,
  white: 0xe6d9bd,
  leadDark: 0x120b18,
  leadEdge: 0x3d3642,
});

const _texCache = new Map();

function bayer4(x, y) {
  const m = [
    0, 8, 2, 10,
    12, 4, 14, 6,
    3, 11, 1, 9,
    15, 7, 13, 5,
  ];
  return m[((y & 3) << 2) | (x & 3)] / 16.0 - 0.5;
}

/**
 * Generate crisp 64x64 / 128x128 NEAREST-filtered procedural retro FX CanvasTextures.
 * Safe in both browser (HTMLCanvasElement) and headless environments (DataTexture fallback).
 */
function getRetroTexture(kind) {
  if (_texCache.has(kind)) return _texCache.get(kind);

  const size = kind === 'leaded_iron' ? 64 : 128;
  const data = new Uint8Array(size * size * 4);

  for (let y = 0; y < size; y++) {
    const v = y / size;
    for (let x = 0; x < size; x++) {
      const u = x / size;
      const d = bayer4(x, y);
      let r = 0.08, g = 0.05, b = 0.10, a = 1.0;

      if (kind === 'amber_rail') {
        const band = Math.max(0, 1 - Math.abs(v - 0.5) * 2.2);
        const chev = 0.5 + 0.5 * Math.sin((u * 6 + Math.abs(v - 0.5) * 4) * Math.PI * 2);
        const e = Math.min(1, band * (0.65 + 0.35 * chev));
        const border = (v < 0.06 || v > 0.94) ? 1 : 0;
        r = border ? 0.07 : 0.82 * (0.35 + 0.65 * e) + Math.max(0, e - 0.55) * 0.6;
        g = border ? 0.04 : 0.58 * (0.35 + 0.65 * e) + Math.max(0, e - 0.55) * 0.55;
        b = border ? 0.10 : 0.28 * (0.35 + 0.65 * e) + Math.max(0, e - 0.55) * 0.35;
      } else if (kind === 'ice_cut') {
        const chev = 0.5 + 0.5 * Math.sin((u * 8 - Math.abs(v - 0.5) * 5) * Math.PI * 2);
        const spine = Math.pow(Math.max(0, 1 - Math.abs(v - 0.5) * 2.1), 1.25);
        const scan = (y & 1) === 0 ? 1.0 : 0.84;
        const e = Math.min(1, spine * (0.55 + 0.45 * chev) * scan);
        r = 0.07 * (1 - e) + 0.68 * e + Math.max(0, e - 0.6) * 0.55;
        g = 0.05 * (1 - e) + 0.84 * e + Math.max(0, e - 0.6) * 0.45;
        b = 0.10 * (1 - e) + 0.80 * e + Math.max(0, e - 0.6) * 0.45;
      } else if (kind === 'dodge_shear') {
        const shear = 0.5 + 0.5 * Math.sin((u * 7 - v * 2.5) * Math.PI * 2);
        const taper = Math.max(0, 1 - Math.abs(v - 0.5) * 2.0);
        const step = shear > (0.35 + 0.35 * d) ? 1 : 0;
        const e = taper * (0.45 + 0.55 * step);
        r = 0.06 + 0.85 * e + Math.max(0, taper - 0.55) * step * 0.35;
        g = 0.04 + 0.60 * e + Math.max(0, taper - 0.55) * step * 0.32;
        b = 0.08 + 0.30 * e + Math.max(0, taper - 0.55) * step * 0.25;
      } else if (kind === 'edge_trail') {
        const lead = Math.max(0, 1 - v * 1.8);
        const fade = Math.pow(Math.min(1, u * 1.25), 0.75);
        const keep = fade * (1 - v * 0.65) > (0.26 + 0.45 * d);
        if (keep) {
          r = 0.48 * (1 - lead) + 0.96 * lead;
          g = 0.14 * (1 - lead) + 0.72 * lead;
          b = 0.10 * (1 - lead) + 0.36 * lead;
          a = 0.95;
        } else {
          r = 0.05; g = 0.03; b = 0.06; a = 0.0;
        }
      } else if (kind === 'parry_fan') {
        const dx = (u - 0.5) * 2;
        const dy = v;
        const rad = Math.hypot(dx, dy);
        const rays = Math.pow(0.5 + 0.5 * Math.cos(Math.atan2(dy, dx) * 14), 2);
        const core = Math.max(0, 1 - rad * 1.2);
        const e = Math.min(1, core * 0.95 + rays * 0.65);
        r = 0.08 * (1 - e) + 0.76 * e + Math.max(0, e - 0.5) * 0.45;
        g = 0.06 * (1 - e) + 0.90 * e + Math.max(0, e - 0.5) * 0.35;
        b = 0.10 * (1 - e) + 0.88 * e + Math.max(0, e - 0.5) * 0.35;
        a = e > (0.18 + 0.35 * d) ? 1.0 : 0.0;
      } else {
        // leaded_iron
        const seam = (Math.abs(u - 0.5) < 0.04 || Math.abs(v - 0.5) < 0.04) ? 0.18 : 0.0;
        r = 0.08 + seam + d * 0.03;
        g = 0.06 + seam + d * 0.03;
        b = 0.11 + seam + d * 0.04;
      }

      // 5-bit Saturn/PSX quantization
      const q = (val) => Math.max(0, Math.min(255, Math.round((Math.floor((val + d / 24) * 24 + 0.5) / 24) * 255)));
      const idx = (y * size + x) * 4;
      data[idx] = q(r);
      data[idx + 1] = q(g);
      data[idx + 2] = q(b);
      data[idx + 3] = Math.round(Math.max(0, Math.min(1, a)) * 255);
    }
  }

  const tex = new THREE.DataTexture(data, size, size, THREE.RGBAFormat);
  tex.magFilter = THREE.NearestFilter;
  tex.minFilter = THREE.NearestFilter;
  tex.wrapS = THREE.RepeatWrapping;
  tex.wrapT = THREE.RepeatWrapping;
  tex.generateMipmaps = false;
  tex.colorSpace = THREE.SRGBColorSpace;
  tex.needsUpdate = true;
  _texCache.set(kind, tex);
  return tex;
}

function makeRetroMaterial(texKind, { mode = 'saturn', additive = false, transparent = false, tint = 0xffffff } = {}) {
  const tex = getRetroTexture(texKind).clone();
  tex.needsUpdate = true;
  const isDC = mode === 'dreamcast';
  return new THREE.MeshBasicMaterial({
    map: tex,
    color: tint,
    side: THREE.DoubleSide,
    transparent: transparent || additive,
    alphaTest: (transparent && !additive) ? 0.35 : 0.0,
    blending: (additive || isDC) ? THREE.AdditiveBlending : THREE.NormalBlending,
    depthWrite: !(additive || isDC),
  });
}

function makeLancetGeometry(length, halfWidth, depth = 0.014) {
  // 8-triangle faceted gothic lancet pointing along +Y from y=0 to y=length
  const s = length * 0.34;
  const r = length * 0.40;
  const verts = new Float32Array([
    0, 0, 0,           -halfWidth, s, 0,   0, r, depth,
    -halfWidth, s, 0,   0, length, 0,      0, r, depth,
    0, 0, 0,            0, r, depth,       halfWidth, s, 0,
    0, r, depth,        0, length, 0,      halfWidth, s, 0,
    0, 0, 0,            0, r, -depth,     -halfWidth, s, 0,
    -halfWidth, s, 0,   0, r, -depth,      0, length, 0,
    0, 0, 0,            halfWidth, s, 0,   0, r, -depth,
    halfWidth, s, 0,    0, length, 0,      0, r, -depth,
  ]);
  const uvs = new Float32Array(24 * 2);
  for (let i = 0; i < 24; i++) {
    uvs[i * 2] = 0.5 + verts[i * 3] / Math.max(halfWidth * 2, 1e-4) * 0.4;
    uvs[i * 2 + 1] = 0.25 + (verts[i * 3 + 1] / Math.max(length, 1e-4)) * 0.5;
  }
  const geo = new THREE.BufferGeometry();
  geo.setAttribute('position', new THREE.BufferAttribute(verts, 3));
  geo.setAttribute('uv', new THREE.BufferAttribute(uvs, 2));
  geo.computeVertexNormals();
  return geo;
}

function makeBeam(a, b, radius, mat, sides = 4) {
  const dir = new THREE.Vector3().subVectors(b, a);
  const len = dir.length();
  const geo = new THREE.CylinderGeometry(radius, radius, Math.max(len, 1e-4), sides, 1, false);
  const mesh = new THREE.Mesh(geo, mat);
  mesh.position.copy(a).add(b).multiplyScalar(0.5);
  mesh.quaternion.setFromUnitVectors(new THREE.Vector3(0, 1, 0), dir.normalize());
  return mesh;
}

function normalizeKind(raw) {
  const k = String(raw || 'block_rail').toLowerCase();
  if (k === 'block' || k === 'tell_guard' || k === 'cue_block_rail') return 'block_rail';
  if (k === 'dodge' || k === 'tell_dodge' || k === 'cue_dodge_arrows') return 'dodge_arrows';
  if (k === 'cut' || k === 'melee_arc' || k === 'cue_cut_ribbon') return 'cut_ribbon';
  if (k === 'thrust' || k === 'cue_thrust_arches') return 'thrust_arches';
  if (k === 'edge' || k === 'trail_edge_slash') return 'edge_slash';
  if (k === 'parry' || k === 'intercept_spark' || k === 'trail_parry_arc') return 'parry_arc';
  return MELEE_CUE_KINDS.includes(k) ? k : 'block_rail';
}

/**
 * Create an animated Saturn/Dreamcast/PSX directional melee cue or weapon trail.
 * @param {string} kind - 'block_rail' | 'dodge_arrows' | 'cut_ribbon' | 'thrust_arches' | 'edge_slash' | 'parry_arc'
 * @param {object} [options]
 * @returns {THREE.Group}
 */
export function createMeleeCue(kind, options = {}) {
  const normKind = normalizeKind(kind);
  const mode = options.mode || 'saturn';
  const baseline = Boolean(options.useBaselineWireframe);
  const scale = options.scale ?? 1.0;

  const root = new THREE.Group();
  root.name = `fx_${normKind}`;
  root.scale.setScalar(scale);

  const leadMat = baseline
    ? new THREE.MeshBasicMaterial({ color: PALETTE.amber, wireframe: true })
    : makeRetroMaterial('leaded_iron', { mode });

  const animParts = {};
  let scrollMat = null;

  if (normKind === 'block_rail') {
    const glowMat = baseline
      ? new THREE.MeshBasicMaterial({ color: options.blocked ? PALETTE.ice : PALETTE.amber })
      : makeRetroMaterial(options.blocked ? 'ice_cut' : 'amber_rail', { mode });
    scrollMat = glowMat;

    // Main rail along X (-0.22..+0.22)
    root.add(makeBeam(new THREE.Vector3(-0.22, 0, 0), new THREE.Vector3(0.22, 0, 0), 0.017, glowMat, 6));
    if (!baseline) {
      root.add(makeBeam(new THREE.Vector3(-0.24, 0, -0.012), new THREE.Vector3(0.24, 0, -0.012), 0.022, leadMat, 4));
    }

    // End caps & outward finials
    for (const s of [-1, 1]) {
      root.add(makeBeam(new THREE.Vector3(s * 0.22, -0.052, 0), new THREE.Vector3(s * 0.22, 0.052, 0), 0.012, leadMat, 4));
      const fin = new THREE.Mesh(makeLancetGeometry(0.068, 0.032), glowMat);
      fin.position.set(s * 0.22, 0, 0);
      fin.rotation.z = s > 0 ? -Math.PI / 2 : Math.PI / 2;
      root.add(fin);
    }

    // Closing upper/lower guard brackets (animated toward y=0 as until -> 0)
    const upperB = new THREE.Mesh(makeLancetGeometry(0.076, 0.048), glowMat);
    upperB.rotation.z = Math.PI;
    upperB.position.set(0, 0.16, 0.008);
    const lowerB = new THREE.Mesh(makeLancetGeometry(0.076, 0.048), glowMat);
    lowerB.position.set(0, -0.16, 0.008);
    root.add(upperB, lowerB);

    // 3 overhead beat-accent pips
    const pips = [];
    for (let i = 0; i < 3; i++) {
      const pip = new THREE.Mesh(makeLancetGeometry(i === 1 ? 0.058 : 0.042, i === 1 ? 0.020 : 0.015), glowMat);
      pip.position.set((i - 1) * 0.062, 0.22, 0.005);
      root.add(pip);
      pips.push(pip);
    }
    animParts.upperBracket = upperB;
    animParts.lowerBracket = lowerB;
    animParts.pips = pips;
    animParts.glowMat = glowMat;
  } else if (normKind === 'dodge_arrows') {
    const glowMat = baseline
      ? new THREE.MeshBasicMaterial({ color: PALETTE.amber })
      : makeRetroMaterial('dodge_shear', { mode });
    scrollMat = glowMat;

    const arrows = [];
    for (const s of [-1, 1]) {
      root.add(makeBeam(new THREE.Vector3(s * 0.125, -0.064, -0.006), new THREE.Vector3(s * 0.125, 0.064, -0.006), 0.009, leadMat, 4));
      const g = new THREE.Group();
      const head = new THREE.Mesh(makeLancetGeometry(0.165, 0.068, 0.018), glowMat);
      head.rotation.z = s > 0 ? -Math.PI / 2 : Math.PI / 2;
      g.add(head);
      g.position.set(s * 0.145, 0, 0);
      root.add(g);
      arrows.push({ sign: s, group: g });
    }
    const pin = new THREE.Group();
    const pTop = new THREE.Mesh(makeLancetGeometry(0.052, 0.020), glowMat);
    pTop.position.y = 0.016;
    const pBot = new THREE.Mesh(makeLancetGeometry(0.052, 0.020), glowMat);
    pBot.rotation.z = Math.PI;
    pBot.position.y = -0.016;
    pin.add(pTop, pBot);
    root.add(pin);
    animParts.arrows = arrows;
    animParts.pin = pin;
  } else if (normKind === 'cut_ribbon') {
    const glowMat = baseline
      ? new THREE.MeshBasicMaterial({ color: PALETTE.ice, side: THREE.DoubleSide })
      : makeRetroMaterial('ice_cut', { mode, additive: mode === 'dreamcast' });
    scrollMat = glowMat;

    const segs = 8;
    const pos = [];
    const uv = [];
    const idx = [];
    const a0 = -Math.PI * 0.80;
    const a1 = -Math.PI * 0.12;
    for (let i = 0; i <= segs; i++) {
      const t = i / segs;
      const ang = a0 + (a1 - a0) * t;
      const w = 0.032 + 0.052 * Math.sin(t * Math.PI * 0.75);
      const r = 0.275;
      const cx = Math.cos(ang);
      const cy = Math.sin(ang);
      const cz = 0.04 * Math.sin(t * Math.PI);
      pos.push(cx * (r - w), cy * (r - w) + 0.22, cz);
      pos.push(cx * (r + w), cy * (r + w) + 0.22, cz);
      uv.push(t, 0.0, t, 1.0);
      if (i < segs) {
        const k = i * 2;
        idx.push(k, k + 1, k + 3, k, k + 3, k + 2);
      }
    }
    const geo = new THREE.BufferGeometry();
    geo.setAttribute('position', new THREE.Float32BufferAttribute(pos, 3));
    geo.setAttribute('uv', new THREE.Float32BufferAttribute(uv, 2));
    geo.setIndex(idx);
    geo.computeVertexNormals();
    root.add(new THREE.Mesh(geo, glowMat));

    const head = new THREE.Mesh(makeLancetGeometry(0.14, 0.075, 0.02), glowMat);
    head.position.set(Math.cos(a1) * 0.275, Math.sin(a1) * 0.275 + 0.22, 0.01);
    head.rotation.z = a1;
    root.add(head);
    animParts.head = head;
  } else if (normKind === 'thrust_arches') {
    const glowMat = baseline
      ? new THREE.MeshBasicMaterial({ color: PALETTE.ice })
      : makeRetroMaterial('ice_cut', { mode });
    scrollMat = glowMat;

    const arches = [];
    for (let i = 0; i < 3; i++) {
      const ag = new THREE.Group();
      const sz = 0.148 - 0.038 * i;
      const pts = [
        new THREE.Vector3(0, -sz, 0),
        new THREE.Vector3(sz * 0.96, -sz * 0.18, 0),
        new THREE.Vector3(sz * 0.76, sz * 0.46, 0),
        new THREE.Vector3(0, sz * 1.12, 0),
        new THREE.Vector3(-sz * 0.76, sz * 0.46, 0),
        new THREE.Vector3(-sz * 0.96, -sz * 0.18, 0),
      ];
      for (let k = 0; k < pts.length; k++) {
        ag.add(makeBeam(pts[k], pts[(k + 1) % pts.length], 0.011 - 0.0015 * i, glowMat, 4));
      }
      const spire = new THREE.Mesh(makeLancetGeometry(sz * 0.34, sz * 0.16, 0.010), glowMat);
      spire.position.set(0, sz * 1.06, 0);
      ag.add(spire);
      ag.position.z = (1 - i) * 0.105; // Y-up glTF depth along Z
      root.add(ag);
      arches.push(ag);
    }
    animParts.arches = arches;
  } else if (normKind === 'edge_slash') {
    const glowMat = baseline
      ? new THREE.MeshBasicMaterial({ color: PALETTE.amber, side: THREE.DoubleSide })
      : makeRetroMaterial('edge_trail', { mode, transparent: true, additive: mode === 'dreamcast' });
    scrollMat = glowMat;

    const segs = 10;
    const pos = [];
    const uv = [];
    const idx = [];
    const a0 = -Math.PI * 0.86;
    const a1 = Math.PI * 0.08;
    for (let i = 0; i <= segs; i++) {
      const t = i / segs;
      const ang = a0 + (a1 - a0) * t;
      const saw = 0.03 * (i % 2 === 0 ? 1 : -0.55) * (1 - t * 0.5);
      const ro = 0.42;
      const ri = 0.21 + saw;
      const yOff = (t - 0.5) * 0.14;
      pos.push(Math.cos(ang) * ro, yOff, Math.sin(ang) * ro);
      pos.push(Math.cos(ang) * ri, yOff - 0.015, Math.sin(ang) * ri);
      uv.push(t, 0.0, t, 1.0);
      if (i < segs) {
        const k = i * 2;
        idx.push(k, k + 1, k + 3, k, k + 3, k + 2);
      }
    }
    const geo = new THREE.BufferGeometry();
    geo.setAttribute('position', new THREE.Float32BufferAttribute(pos, 3));
    geo.setAttribute('uv', new THREE.Float32BufferAttribute(uv, 2));
    geo.setIndex(idx);
    geo.computeVertexNormals();
    const strip = new THREE.Mesh(geo, glowMat);
    root.add(strip);
    animParts.strip = strip;
  } else if (normKind === 'parry_arc') {
    const glowMat = baseline
      ? new THREE.MeshBasicMaterial({ color: PALETTE.ice })
      : makeRetroMaterial('parry_fan', { mode, transparent: true, additive: mode !== 'psx' });
    scrollMat = glowMat;

    root.add(makeBeam(new THREE.Vector3(-0.24, 0, 0), new THREE.Vector3(0.24, 0, 0), 0.016, glowMat, 6));
    const fan = new THREE.Group();
    const degs = [-68, -44, -22, 0, 22, 44, 68];
    degs.forEach((deg, idx) => {
      const rad = (deg * Math.PI) / 180;
      const len = idx === 3 ? 0.27 : (idx === 2 || idx === 4 ? 0.22 : 0.17);
      const shard = new THREE.Mesh(makeLancetGeometry(len, idx === 3 ? 0.032 : 0.022, 0.012), glowMat);
      shard.rotation.z = -rad;
      fan.add(shard);
    });
    root.add(fan);
    animParts.fan = fan;
  }

  root.userData = {
    kind: normKind,
    mode,
    baseline,
    scrollMat,
    animParts,
    baseScale: scale,
  };
  return root;
}

/**
 * Update melee cue or weapon trail animation synchronized to 100 BPM (0.6 s beat).
 * @param {THREE.Group} fx
 * @param {number} t - elapsed time in seconds
 * @param {number} [beatPhase] - fractional beat phase in [0, 1)
 * @param {object} [state] - optional gameplay state ({ until, blocked, aligned, progress })
 */
export function updateMeleeCue(fx, t, beatPhase = (t / BEAT_SECONDS) % 1.0, state = {}) {
  if (!fx || !fx.userData) return;
  const { kind, scrollMat, animParts, baseScale } = fx.userData;
  const pulse = Math.pow(1.0 - beatPhase, 2.0);
  // Default 2-beat wind-up countdown in [0, 1]
  const until = state.until !== undefined ? state.until : 1.0 - ((t / (BEAT_SECONDS * WINDUP_BEATS)) % 1.0);

  if (scrollMat && scrollMat.map) {
    if (kind === 'cut_ribbon' || kind === 'edge_slash') {
      scrollMat.map.offset.x = -(t * 2.4) % 1.0;
    } else if (kind === 'dodge_arrows') {
      scrollMat.map.offset.x = -(t * 1.8) % 1.0;
    } else if (kind === 'block_rail') {
      scrollMat.map.offset.x = (t * 0.75) % 1.0;
    }
  }

  if (kind === 'block_rail') {
    const gap = 0.042 + 0.135 * Math.max(0, Math.min(1, until));
    if (animParts.upperBracket) animParts.upperBracket.position.y = gap + 0.055;
    if (animParts.lowerBracket) animParts.lowerBracket.position.y = -(gap + 0.055);
    if (animParts.pips) {
      const beatsLeft = Math.min(3, Math.max(1, Math.ceil(until * 3)));
      animParts.pips.forEach((p, idx) => {
        p.visible = idx < beatsLeft;
        const sc = (idx === 0 ? 1.0 : 0.85) * (1.0 + 0.24 * pulse);
        p.scale.setScalar(sc);
      });
    }
    if (animParts.glowMat) {
      const targetColor = (state.blocked || state.aligned) ? PALETTE.iceHot : 0xffffff;
      animParts.glowMat.color.setHex(targetColor);
    }
  } else if (kind === 'dodge_arrows') {
    const surge = 0.145 + 0.032 * (1.0 - until) + 0.012 * pulse;
    (animParts.arrows || []).forEach(({ sign, group }) => {
      group.position.x = sign * surge;
    });
    if (animParts.pin) {
      const prog = state.progress !== undefined ? state.progress : Math.sin(t * Math.PI / BEAT_SECONDS) * 0.8;
      animParts.pin.position.x = 0.115 * prog;
    }
  } else if (kind === 'cut_ribbon') {
    fx.scale.setScalar(baseScale * (0.96 + 0.08 * pulse));
  } else if (kind === 'thrust_arches') {
    (animParts.arches || []).forEach((arch, idx) => {
      const phase = ((t / BEAT_SECONDS) - idx * 0.22) % 1.0;
      const p = phase < 0 ? phase + 1.0 : phase;
      const wave = Math.sin(p * Math.PI);
      arch.scale.setScalar(0.94 + 0.14 * wave);
    });
  } else if (kind === 'edge_slash') {
    const cyc = (t % 0.6) / 0.24; // 0.24 s melee_arc preset inside 100 BPM beat
    const active = cyc <= 1.0;
    fx.visible = active;
    if (active) {
      fx.rotation.y = -0.85 + cyc * 1.95;
      fx.scale.setScalar(baseScale * (0.85 + 0.25 * Math.sin(cyc * Math.PI)));
    }
  } else if (kind === 'parry_arc') {
    const cyc = (t % 0.6) / 0.24; // 0.24 s intercept_spark / Parry window
    const active = cyc <= 1.0;
    fx.visible = active;
    if (active && animParts.fan) {
      const burst = 0.65 + 0.55 * Math.sin(cyc * Math.PI * 0.85);
      animParts.fan.scale.set(burst, burst * (1.0 + 0.15 * pulse), 1.0);
    }
  }
}

export function disposeMeleeCue(fx) {
  if (!fx) return;
  fx.traverse((child) => {
    if (child.geometry) child.geometry.dispose();
    if (child.material) {
      if (child.material.map) child.material.map.dispose();
      child.material.dispose();
    }
  });
}
