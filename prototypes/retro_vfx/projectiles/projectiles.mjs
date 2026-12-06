/**
 * projectiles.mjs — Saturn / Dreamcast / PSX ranged danmaku projectiles,
 * 5 ammo silhouettes, and 2-beat emitter wind-up tell for Vesper Ossuary.
 *
 * Preserves exact native/combat_fx.hpp readability rules:
 *   - Hollow open centers on `catch` diamonds (ice-white/cyan)
 *   - Clear adjacent lane visibility on `hazard` crossed razor-fins (amber)
 *   - Head-facing orientation + visor-shrink distance clamping:
 *       s = incoming ? min(size, max(0.028, distance * 0.18)) : size
 *   - Crisp THREE.NearestFilter procedural Bayer-dithered retro textures
 */

import * as THREE from '../../../tools/three_rhythm/node_modules/three/build/three.module.js';

export const PROJECTILE_KINDS = [
  'catch',
  'hazard',
  'return',
  'shot',
  'rune',
  'tell',
  'ammo_ball',
  'ammo_heavy',
  'ammo_cinder',
  'ammo_bile',
  'ammo_aether',
];

export const COLORS = {
  amber: 0xc98b44,
  amberEmber: 0xff6e28,
  ice: 0xa6dce6,
  iceRim: 0x9ab0b5,
  white: 0xe6dcc2,
  rune: 0x76f0d8,
  brass: 0xad8d58,
  iron: 0x525c60,
  silver: 0xc2ccd0,
  copper: 0x5c8a7e,
  bile: 0x7ee662,
  aether: 0x6cd8ff,
};

const _texCache = new Map();

function makeRetroTexture(key, primaryHex, secondaryHex, pattern = 'dither') {
  if (_texCache.has(key)) return _texCache.get(key);
  const size = 64;
  const data = new Uint8Array(size * size * 4);
  const c1 = new THREE.Color(primaryHex);
  const c2 = new THREE.Color(secondaryHex);
  const bayer4 = [
    [0, 8, 2, 10],
    [12, 4, 14, 6],
    [3, 11, 1, 9],
    [15, 7, 13, 5],
  ];

  for (let y = 0; y < size; y++) {
    for (let x = 0; x < size; x++) {
      const idx = (y * size + x) * 4;
      const b = bayer4[y & 3][x & 3] / 16.0;
      let t = 0.5;
      let alpha = 255;
      if (pattern === 'stripe') {
        const band = ((x + y) >> 2) & 1;
        t = band ? 0.85 : 0.25;
      } else if (pattern === 'wake') {
        const u = y / (size - 1);
        t = 1.0 - u;
        alpha = u > b ? 255 : 0;
      } else if (pattern === 'grit') {
        const h = ((x * 73856093) ^ (y * 19349663)) & 255;
        t = h / 255.0 > b ? 0.82 : 0.35;
      } else {
        t = (x / size) > b ? 0.88 : 0.42;
      }
      const r = THREE.MathUtils.lerp(c2.r, c1.r, t);
      const g = THREE.MathUtils.lerp(c2.g, c1.g, t);
      const bl = THREE.MathUtils.lerp(c2.b, c1.b, t);
      data[idx] = Math.round(r * 255);
      data[idx + 1] = Math.round(g * 255);
      data[idx + 2] = Math.round(bl * 255);
      data[idx + 3] = alpha;
    }
  }
  const tex = new THREE.DataTexture(data, size, size, THREE.RGBAFormat);
  tex.magFilter = THREE.NearestFilter;
  tex.minFilter = THREE.NearestFilter;
  tex.wrapS = THREE.RepeatWrapping;
  tex.wrapT = THREE.RepeatWrapping;
  tex.generateMipmaps = false;
  tex.needsUpdate = true;
  _texCache.set(key, tex);
  return tex;
}

function makeMat(key, primaryHex, secondaryHex, { emissive = false, additive = false, pattern = 'grit', side = THREE.FrontSide } = {}) {
  const map = makeRetroTexture(`${key}_${pattern}`, primaryHex, secondaryHex, pattern);
  if (additive) {
    return new THREE.MeshBasicMaterial({
      map,
      transparent: true,
      opacity: 0.92,
      blending: THREE.AdditiveBlending,
      depthWrite: false,
      side,
    });
  }
  if (emissive) {
    return new THREE.MeshStandardMaterial({
      map,
      emissive: new THREE.Color(primaryHex),
      emissiveMap: map,
      emissiveIntensity: 1.25,
      roughness: 0.72,
      metalness: 0.1,
      flatShading: true,
      side,
    });
  }
  return new THREE.MeshStandardMaterial({
    map,
    roughness: 0.80,
    metalness: 0.48,
    flatShading: true,
    side,
  });
}

function addRod(parent, a, b, radius, mat, radialSegments = 4) {
  const va = new THREE.Vector3(...a);
  const vb = new THREE.Vector3(...b);
  const dir = new THREE.Vector3().subVectors(vb, va);
  const len = dir.length();
  if (len < 1e-5) return null;
  const geo = new THREE.CylinderGeometry(radius, radius, len, radialSegments, 1);
  const mesh = new THREE.Mesh(geo, mat);
  mesh.position.copy(va).addScaledVector(dir, 0.5);
  mesh.quaternion.setFromUnitVectors(new THREE.Vector3(0, 1, 0), dir.normalize());
  parent.add(mesh);
  return mesh;
}

function buildWakeStrips(parent, colorHex, dimHex, baseSize) {
  const wakes = [];
  const mat = makeMat(`wake_${colorHex}`, colorHex, dimHex, { additive: true, pattern: 'wake', side: THREE.DoubleSide });
  for (let i = 1; i <= 2; i++) {
    const geo = new THREE.PlaneGeometry(baseSize * 0.52, baseSize * 0.14);
    const m = new THREE.Mesh(geo, mat);
    m.position.set(0, 0, -baseSize * (0.95 + i * 0.48));
    parent.add(m);
    wakes.push(m);
  }
  return wakes;
}

/**
 * Create a Saturn/DC/PSX ranged projectile, ammo cartridge, or emitter tell group.
 * Local +Z is forward along the flight direction; Y is up.
 * @param {string} kind - One of PROJECTILE_KINDS
 * @param {object} [options] - { diameter, power, velocity, mode }
 */
export function createProjectile(kind = 'hazard', options = {}) {
  const diameter = options.diameter ?? 0.24;
  const power = options.power ?? 12.0;
  const baseSize = THREE.MathUtils.clamp(diameter * 0.5, 0.045, 0.24);
  const root = new THREE.Group();
  root.name = `retro_proj_${kind}`;

  const head = new THREE.Group();
  head.name = 'head_face';
  root.add(head);

  const tail = new THREE.Group();
  tail.name = 'flight_tail';
  root.add(tail);

  let wakes = [];
  let spinner = null;
  let shutters = [];

  if (kind === 'catch') {
    const iceMat = makeMat('ice', COLORS.ice, COLORS.white, { emissive: true, pattern: 'dither' });
    const rimMat = makeMat('ice_rim', COLORS.iceRim, COLORS.iron, { pattern: 'grit' });
    spinner = new THREE.Group();
    head.add(spinner);
    const s = baseSize;
    const pts = [[0, s, 0], [s, 0, 0], [0, -s, 0], [-s, 0, 0]];
    for (let i = 0; i < 4; i++) {
      addRod(spinner, pts[i], pts[(i + 1) % 4], s * 0.085, iceMat, 4);
      const cap = new THREE.Mesh(new THREE.OctahedronGeometry(s * 0.14, 0), rimMat);
      cap.position.set(...pts[i]);
      spinner.add(cap);
    }
    wakes = buildWakeStrips(tail, COLORS.ice, COLORS.white, s);
  } else if (kind === 'hazard') {
    const ambMat = makeMat('amber', COLORS.amber, COLORS.amberEmber, { emissive: true, pattern: 'stripe' });
    const coreMat = makeMat('brass', COLORS.brass, COLORS.iron, { pattern: 'grit' });
    const s = baseSize;
    for (const sign of [-1, 1]) {
      addRod(head, [sign * s * 0.68, -s * 0.68, 0], [-sign * s * 0.68, s * 0.68, 0], s * 0.085, ambMat, 4);
    }
    // Lower inverted hazard warning chevron
    addRod(head, [-s * 0.76, 0, 0], [0, -s * 0.82, 0], s * 0.075, ambMat, 4);
    addRod(head, [0, -s * 0.82, 0], [s * 0.76, 0, 0], s * 0.075, ambMat, 4);
    const core = new THREE.Mesh(new THREE.OctahedronGeometry(s * 0.22, 0), coreMat);
    head.add(core);
    // Ember spike tail along -Z
    const tailGeo = new THREE.ConeGeometry(s * 0.14, s * 2.0, 4);
    tailGeo.rotateX(-Math.PI / 2);
    const ember = new THREE.Mesh(tailGeo, makeMat('cinder', COLORS.amberEmber, COLORS.amber, { emissive: true, pattern: 'dither' }));
    ember.position.set(0, 0, -s * 1.0);
    tail.add(ember);
    wakes = buildWakeStrips(tail, COLORS.amber, COLORS.amberEmber, s);
  } else if (kind === 'return') {
    const iceMat = makeMat('ice_ret', COLORS.white, COLORS.ice, { emissive: true, pattern: 'dither' });
    const s = baseSize;
    for (const zOff of [-0.25, 0.22]) {
      for (const sign of [-1, 1]) {
        addRod(tail, [sign * s * 0.72, -s * 0.45, s * zOff], [0, s * 0.55, s * zOff + s * 0.18], s * 0.08, iceMat, 4);
      }
    }
    wakes = buildWakeStrips(tail, COLORS.white, COLORS.ice, s);
  } else if (kind === 'shot' || kind === 'rune') {
    const isRune = kind === 'rune';
    const ext = isRune ? 2.5 : 1.45;
    const s = baseSize;
    const mainMat = makeMat(
      isRune ? 'rune' : 'shot',
      isRune ? COLORS.rune : COLORS.white,
      isRune ? COLORS.ice : COLORS.amber,
      { emissive: true, pattern: 'stripe' }
    );
    const tipGeo = new THREE.ConeGeometry(s * 0.28, s * 1.4, 4);
    tipGeo.rotateX(Math.PI / 2);
    const tip = new THREE.Mesh(tipGeo, mainMat);
    tip.position.set(0, 0, s * 0.65);
    tail.add(tip);
    addRod(tail, [0, 0, -s * ext], [0, 0, s * 0.8], s * 0.065, mainMat, 4);
    addRod(tail, [0, -s * 0.5, 0], [0, s * 0.5, 0], s * 0.055, mainMat, 4);
    if (isRune) {
      spinner = new THREE.Group();
      for (const zOff of [-s * 0.9, -s * 1.6]) {
        const ring = new THREE.Mesh(new THREE.TorusGeometry(s * 0.45, s * 0.04, 4, 6), mainMat);
        ring.position.set(0, 0, zOff);
        spinner.add(ring);
      }
      tail.add(spinner);
    }
    wakes = buildWakeStrips(tail, isRune ? COLORS.rune : COLORS.white, COLORS.ice, s);
  } else if (kind === 'tell') {
    const ambMat = makeMat('tell_amb', COLORS.amber, COLORS.amberEmber, { emissive: true, pattern: 'dither' });
    const brassMat = makeMat('tell_br', COLORS.brass, COLORS.iron, { pattern: 'grit' });
    const r = Math.max(0.18, baseSize * 1.4);
    const ring = new THREE.Mesh(new THREE.TorusGeometry(r, r * 0.075, 4, 8), brassMat);
    head.add(ring);
    for (let k = 0; k < 8; k++) {
      const a = (Math.PI * 2 * k) / 8;
      const pivot = new THREE.Group();
      pivot.rotation.z = a;
      const blade = new THREE.Mesh(new THREE.ConeGeometry(r * 0.14, r * 0.55, 4), ambMat);
      blade.position.set(0, r * 0.68, 0);
      blade.rotation.z = Math.PI;
      pivot.add(blade);
      head.add(pivot);
      shutters.push(pivot);
    }
    spinner = new THREE.Group();
    const s = r * 0.45;
    const pts = [[0, s, 0.02], [s, 0, 0.02], [0, -s, 0.02], [-s, 0, 0.02]];
    for (let i = 0; i < 4; i++) addRod(spinner, pts[i], pts[(i + 1) % 4], s * 0.09, ambMat, 4);
    head.add(spinner);
  } else if (kind.startsWith('ammo_')) {
    const brassMat = makeMat('ammo_br', COLORS.brass, COLORS.iron, { pattern: 'grit' });
    const casing = new THREE.Mesh(new THREE.CylinderGeometry(0.015, 0.017, 0.042, 6), brassMat);
    casing.position.y = 0.021;
    head.add(casing);
    const tipColor = {
      ammo_ball: COLORS.silver,
      ammo_heavy: COLORS.iron,
      ammo_cinder: COLORS.amberEmber,
      ammo_bile: COLORS.bile,
      ammo_aether: COLORS.aether,
    }[kind] ?? COLORS.silver;
    const isGlow = kind === 'ammo_cinder' || kind === 'ammo_bile' || kind === 'ammo_aether';
    const tipMat = makeMat(`tip_${kind}`, tipColor, COLORS.white, { emissive: isGlow, pattern: 'dither' });
    const tipGeo = kind === 'ammo_ball'
      ? new THREE.OctahedronGeometry(0.017, 0)
      : kind === 'ammo_heavy'
        ? new THREE.CylinderGeometry(0.016, 0.019, 0.040, 6)
        : new THREE.ConeGeometry(0.016, 0.056, 6);
    const tip = new THREE.Mesh(tipGeo, tipMat);
    tip.position.y = 0.062;
    head.add(tip);
  }

  root.userData = {
    kind,
    baseSize,
    power,
    velocity: options.velocity ? new THREE.Vector3().copy(options.velocity) : new THREE.Vector3(0, 0, 6),
    head,
    tail,
    wakes,
    spinner,
    shutters,
  };
  return root;
}

const _tmpToViewer = new THREE.Vector3();
const _tmpForward = new THREE.Vector3();
const _tmpQuat = new THREE.Quaternion();

/**
 * Update projectile pose, head-facing orientation, visor-shrink distance clamping,
 * wake pulse, and 2-beat emitter tell shutter convergence.
 * @param {THREE.Group} fx
 * @param {number} dt - Delta seconds
 * @param {number} age - Total elapsed seconds since spawn
 * @param {THREE.Vector3} [viewerPos] - Tracked head/camera world position
 */
export function updateProjectile(fx, dt, age, viewerPos = null) {
  const ud = fx.userData;
  if (!ud) return;
  const { kind, baseSize, velocity, head, wakes, spinner, shutters } = ud;

  // Align flight tail along velocity vector
  const speed = velocity.length();
  if (speed > 1e-4 && !kind.startsWith('ammo_') && kind !== 'tell') {
    _tmpForward.copy(velocity).normalize();
    _tmpQuat.setFromUnitVectors(new THREE.Vector3(0, 0, 1), _tmpForward);
    fx.quaternion.copy(_tmpQuat);
  }

  // Incoming catch/hazard silhouettes face the tracked head and shrink near the visor
  const incoming = (kind === 'catch' || kind === 'hazard') && viewerPos != null;
  if (incoming) {
    _tmpToViewer.subVectors(viewerPos, fx.position);
    const distance = _tmpToViewer.length();
    if (distance > 1e-4) {
      head.lookAt(viewerPos);
      // Exact combat_fx.hpp line 39 visor-shrink formula:
      const s = Math.min(baseSize, Math.max(0.028, distance * 0.18));
      const scale = s / baseSize;
      head.scale.setScalar(scale);
    }
  } else {
    head.scale.setScalar(1.0);
  }

  // Spin hollow catch diamond / rune wake rings / tell core
  if (spinner) {
    spinner.rotation.z = age * (kind === 'catch' ? 3.2 : 4.5);
  }

  // 2-beat (1.2s at 100 BPM) enemy emitter tell shutter convergence
  if (kind === 'tell' && shutters.length) {
    const beatPhase = (age % 1.2) / 1.2;
    const close = 0.55 + 0.45 * (1.0 - beatPhase);
    for (const pivot of shutters) {
      const blade = pivot.children[0];
      if (blade) blade.position.y = Math.max(0.18, baseSize * 1.4) * 0.72 * close;
    }
    if (viewerPos) head.lookAt(viewerPos);
  }

  // Pulse wake strips matching combat_fx.hpp line 60: 0.75 + 0.25 * sin(age * 8 - i * 0.8)
  for (let i = 0; i < wakes.length; i++) {
    const pulse = 0.75 + 0.25 * Math.sin(age * 8.0 - (i + 1) * 0.8);
    wakes[i].scale.set(pulse, 1.0, 1.0);
  }
}
