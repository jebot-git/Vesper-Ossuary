// Shared PSX / Sega Saturn humanoid modeling, T-pose rigged GLB, and animated MD3 (IDP3 v15) pipeline.
// Uses Three.js from tools/three_rhythm/node_modules (zero extra npm installs required).

import * as THREE from '../../../tools/three_rhythm/node_modules/three/build/three.module.js';
import { GLTFExporter } from '../../../tools/three_rhythm/node_modules/three/examples/jsm/exporters/GLTFExporter.js';
import { deflateSync, crc32 } from 'node:zlib';
import { writeFileSync, mkdirSync, readFileSync, existsSync } from 'node:fs';
import { dirname, join, basename } from 'node:path';

// Polyfill FileReader for headless Node GLTFExporter usage (matching tools/three_rhythm/gltf.mjs)
if (typeof globalThis.FileReader === 'undefined') {
  globalThis.FileReader = class FileReader {
    readAsArrayBuffer(blob) {
      blob.arrayBuffer().then((result) => {
        this.result = result;
        if (typeof this.onloadend === 'function') this.onloadend();
      });
    }
  };
}

// ---------------------------------------------------------------------------
// 1. Vesper Ossuary PSX / Saturn Palette & Procedural 256x256 NEAREST Atlas
// ---------------------------------------------------------------------------
export const MATERIALS = [
  'oxblood',   // 0  - liturgical cloth
  'brass',     // 1  - tarnished brass fittings
  'bone',      // 2  - chalky bone / skull
  'teal',      // 3  - desaturated infirmary glaze
  'tissue',    // 4  - striated anatomical muscle / blood
  'membrane',  // 5  - translucent veined pleural / sac
  'wax',       // 6  - melted tallow / anatomical wax
  'velvet',    // 7  - deep funerary velvet
  'iron',      // 8  - forged dark iron / chains
  'porcelain', // 9  - cracked mask / bridal porcelain
  'linen',     // 10 - stained hospital gauze / shroud
  'ember',     // 11 - backlit heart-core / candle glow
  'glass',     // 12 - surgical specimen jar / phial
  'dark',      // 13 - deep shadow / soot / crevice
  'hide',      // 14 - stitched leather / pale flesh
  'wood',      // 15 - coffin timber / polearm shaft
];

const PALETTE_RGB = {
  oxblood:   [114,  42,  56],
  brass:     [180, 138,  74],
  bone:      [216, 202, 172],
  teal:      [ 74, 134, 136],
  tissue:    [156,  62,  70],
  membrane:  [202, 138, 130],
  wax:       [224, 190, 146],
  velvet:    [ 76,  42,  66],
  iron:      [ 86,  92, 102],
  porcelain: [222, 214, 204],
  linen:     [186, 174, 150],
  ember:     [244, 158,  72],
  glass:     [ 92, 156, 160],
  dark:      [ 36,  34,  42],
  hide:      [136,  98,  86],
  wood:      [114,  80,  58],
};

// 4x4 Bayer matrix for authentic 5-bit PSX ordered dithering
const BAYER4 = [
  [ 0,  8,  2, 10],
  [12,  4, 14,  6],
  [ 3, 11,  1,  9],
  [15,  7, 13,  5],
];

function hash2d(x, y, seed) {
  let n = Math.imul(x, 374761393) + Math.imul(y, 668265263) + Math.imul(seed, 1442695041);
  n = (n ^ (n >>> 13)) * 1274126177;
  return ((n ^ (n >>> 16)) >>> 0) / 4294967295;
}

function tileDetail(name, lx, ly, n) {
  const s = Math.sin;
  const g = n - 0.5;
  switch (name) {
    case 'oxblood':
      return 0.09 * s(lx * 1.6) + 0.09 * s(ly * 1.6) + 0.14 * g - (ly > 50 ? 0.12 : 0);
    case 'brass':
      return 0.14 * s(ly * 0.6 + s(lx * 0.25)) + 0.10 * g + ((lx % 16 === 2 && ly % 16 === 2) ? 0.22 : 0);
    case 'bone':
      return 0.10 * s(lx * 0.35 + 1.5 * s(ly * 0.18)) + 0.08 * g - (Math.abs(s(lx * 0.15 + ly * 0.22)) < 0.06 ? 0.20 : 0);
    case 'teal':
      return 0.12 * s(lx * 0.22 + ly * 0.18) + 0.12 * g;
    case 'tissue':
      return 0.18 * s(ly * 0.8 + 2.0 * s(lx * 0.14)) + 0.12 * g;
    case 'membrane':
      return 0.14 * s(lx * 0.3 + ly * 0.3) - (Math.abs(s(lx * 0.2 - ly * 0.28)) < 0.08 ? 0.24 : 0) + 0.08 * g;
    case 'wax':
      return 0.14 * s(lx * 0.45) + 0.08 * s(ly * 0.18) + 0.06 * g;
    case 'velvet':
      return 0.10 * s(lx * 2.0) + 0.10 * s(ly * 2.0) + 0.12 * g;
    case 'iron':
      return 0.16 * g + 0.08 * s(lx * 0.5 + ly * 0.4) - (n > 0.86 ? 0.22 : 0);
    case 'porcelain':
      return 0.04 * g - (Math.abs(s(lx * 0.13 + 0.9 * s(ly * 0.16))) < 0.045 ? 0.26 : 0);
    case 'linen':
      return 0.11 * s(lx * 1.9) + 0.11 * s(ly * 1.9) + 0.14 * g - ((lx + ly) % 24 < 3 ? 0.10 : 0);
    case 'ember':
      return 0.18 * s(lx * 0.35) * s(ly * 0.35) + 0.12 * g;
    case 'glass':
      return 0.16 * s((lx + ly) * 0.25) + (Math.abs(lx - ly) < 4 ? 0.24 : 0) + 0.06 * g;
    case 'dark':
      return 0.12 * g + 0.06 * s(lx * 0.4 + ly * 0.4);
    case 'hide':
      return 0.15 * g + 0.10 * s(ly * 0.3 + s(lx * 0.2)) - (lx % 32 === 16 && ly % 6 < 3 ? 0.24 : 0);
    case 'wood':
      return 0.18 * s(lx * 0.55 + 2.0 * s(ly * 0.09)) + 0.08 * g;
    default:
      return 0.10 * g;
  }
}

let _cachedAtlasPng = null;

export function buildPsxAtlasPng() {
  if (_cachedAtlasPng) return _cachedAtlasPng;
  const size = 256;
  const cell = 64;
  const rgba = Buffer.alloc(size * size * 4);

  for (let tile = 0; tile < 16; tile++) {
    const name = MATERIALS[tile];
    const base = PALETTE_RGB[name];
    const tx = (tile % 4) * cell;
    const ty = Math.floor(tile / 4) * cell;
    for (let ly = 0; ly < cell; ly++) {
      for (let lx = 0; lx < cell; lx++) {
        const px = tx + lx;
        const py = ty + ly;
        const n = hash2d(lx, ly, tile + 17);
        const mod = 1.0 + tileDetail(name, lx, ly, n);
        // Subtle 5-bit PSX Bayer dither (32 levels per channel)
        const dither = (BAYER4[py & 3][px & 3] / 16.0 - 0.5) * 6.0;
        const idx = (py * size + px) * 4;
        for (let c = 0; c < 3; c++) {
          let v = base[c] * mod + dither;
          v = Math.max(0, Math.min(255, Math.round(v / 8) * 8));
          rgba[idx + c] = v;
        }
        rgba[idx + 3] = 255;
      }
    }
  }

  const chunk = (typeStr, data) => {
    const type = Buffer.from(typeStr, 'ascii');
    const len = Buffer.alloc(4);
    len.writeUInt32BE(data.length, 0);
    const sum = Buffer.alloc(4);
    sum.writeUInt32BE(crc32(Buffer.concat([type, data])) >>> 0, 0);
    return Buffer.concat([len, type, data, sum]);
  };

  const ihdr = Buffer.alloc(13);
  ihdr.writeUInt32BE(size, 0);
  ihdr.writeUInt32BE(size, 4);
  ihdr[8] = 8; // bit depth
  ihdr[9] = 6; // RGBA
  const raw = Buffer.alloc(size * (size * 4 + 1));
  for (let y = 0; y < size; y++) {
    raw[y * (size * 4 + 1)] = 0;
    rgba.copy(raw, y * (size * 4 + 1) + 1, y * size * 4, (y + 1) * size * 4);
  }
  const png = Buffer.concat([
    Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]),
    chunk('IHDR', ihdr),
    chunk('IDAT', deflateSync(raw, { level: 9 })),
    chunk('IEND', Buffer.alloc(0)),
  ]);
  _cachedAtlasPng = png;
  return png;
}

function atlasUV(matIndex, u, v) {
  const col = matIndex % 4;
  const row = Math.floor(matIndex / 4);
  const pad = 4 / 256;
  const span = 56 / 256;
  const cu = Math.max(0, Math.min(1, u));
  const cv = Math.max(0, Math.min(1, v));
  return [col * 0.25 + pad + cu * span, row * 0.25 + pad + cv * span];
}

// ---------------------------------------------------------------------------
// 2. Canonical T-Posed Humanoid Rig & PSX/Saturn Faceted Geometry Builder
// ---------------------------------------------------------------------------
const V3 = (p) => new THREE.Vector3(p[0], p[1], p[2]);

export class PsxBuilder {
  constructor(opts = {}) {
    this.name = opts.name || 'enemy';
    this.targetHeight = opts.height ?? 1.85;
    this.bones = [];
    this.boneMap = new Map();
    this.pieces = []; // { joint, mat, positions, uvs, indices, tint }
    this.rigMeta = { height: this.targetHeight, ...opts };
    this._initHumanoidSkeleton(opts);
  }

  joint(name, parentName, worldPos, role = 'body') {
    if (this.boneMap.has(name)) throw new Error(`Duplicate joint: ${name}`);
    const world = V3(worldPos);
    const bone = new THREE.Bone();
    bone.name = name;
    if (parentName) {
      const parent = this.boneMap.get(parentName);
      if (!parent) throw new Error(`Unknown parent joint: ${parentName}`);
      bone.position.copy(world).sub(parent.world);
      parent.bone.add(bone);
    } else {
      bone.position.copy(world);
    }
    const entry = { name, parent: parentName, bone, world: world.clone(), restPos: bone.position.clone(), role, index: this.bones.length };
    this.bones.push(entry);
    this.boneMap.set(name, entry);
    return entry;
  }

  pos(jointName, offset = [0, 0, 0]) {
    const b = this.boneMap.get(jointName);
    if (!b) throw new Error(`Unknown joint: ${jointName}`);
    return [b.world.x + offset[0], b.world.y + offset[1], b.world.z + offset[2]];
  }

  _initHumanoidSkeleton(opts) {
    const h = this.targetHeight;
    const s = h / 1.85;
    const legH = opts.legLength ?? 0.90 * s;
    const hipW = opts.hipWidth ?? 0.11 * s;
    const shoulderW = opts.shoulderWidth ?? 0.21 * s;
    const shoulderY = opts.shoulderY ?? 1.46 * s;
    const upperArm = opts.upperArmLength ?? 0.29 * s;
    const forearm = opts.forearmLength ?? 0.27 * s;
    const handLen = opts.handLength ?? 0.11 * s;
    const hunch = opts.torsoHunch ?? 0.02 * s;
    const neckY = opts.neckY ?? 1.54 * s;
    const headY = opts.headY ?? 1.65 * s;

    this.joint('root', null, [0, 0, 0], 'root');
    this.joint('pelvis', 'root', [0, legH, 0], 'pelvis');
    this.joint('spine', 'pelvis', [0, legH + 0.18 * s, hunch * 0.4], 'spine');
    this.joint('chest', 'spine', [0, legH + 0.39 * s, hunch], 'chest');
    this.joint('neck', 'chest', [0, neckY, hunch * 1.15], 'neck');
    this.joint('head', 'neck', [0, headY, hunch * 1.35], 'head');
    this.joint('jaw', 'head', [0, headY - 0.04 * s, hunch * 1.35 + 0.06 * s], 'jaw');

    // Weakpoint socket (default on front of chest; customizable)
    const wpParent = opts.weakpointParent || 'chest';
    const wpOff = opts.weakpointOffset || [0, 0.03 * s, 0.13 * s];
    this.joint('weakpoint', wpParent, this.pos(wpParent, wpOff), 'weakpoint');

    // Left arm (+X in strict T-pose)
    this.joint('shoulder_l', 'chest', [shoulderW * 0.62, shoulderY, hunch * 0.85], 'shoulder_l');
    this.joint('upper_arm_l', 'shoulder_l', [shoulderW, shoulderY, hunch * 0.85], 'upper_arm_l');
    this.joint('forearm_l', 'upper_arm_l', [shoulderW + upperArm, shoulderY, hunch * 0.85], 'forearm_l');
    this.joint('hand_l', 'forearm_l', [shoulderW + upperArm + forearm, shoulderY, hunch * 0.85], 'hand_l');
    this.joint('weapon_l', 'hand_l', [shoulderW + upperArm + forearm + handLen, shoulderY, hunch * 0.85], 'weapon_l');

    // Right arm (-X in strict T-pose)
    this.joint('shoulder_r', 'chest', [-shoulderW * 0.62, shoulderY, hunch * 0.85], 'shoulder_r');
    this.joint('upper_arm_r', 'shoulder_r', [-shoulderW, shoulderY, hunch * 0.85], 'upper_arm_r');
    this.joint('forearm_r', 'upper_arm_r', [-(shoulderW + upperArm), shoulderY, hunch * 0.85], 'forearm_r');
    this.joint('hand_r', 'forearm_r', [-(shoulderW + upperArm + forearm), shoulderY, hunch * 0.85], 'hand_r');
    this.joint('weapon_r', 'hand_r', [-(shoulderW + upperArm + forearm + handLen), shoulderY, hunch * 0.85], 'weapon_r');

    // Left leg (+X)
    this.joint('thigh_l', 'pelvis', [hipW, legH - 0.03 * s, 0], 'thigh_l');
    this.joint('shin_l', 'thigh_l', [hipW, legH * 0.50, 0.02 * s], 'shin_l');
    this.joint('foot_l', 'shin_l', [hipW, 0.07 * s, 0.01 * s], 'foot_l');

    // Right leg (-X)
    this.joint('thigh_r', 'pelvis', [-hipW, legH - 0.03 * s, 0], 'thigh_r');
    this.joint('shin_r', 'thigh_r', [-hipW, legH * 0.50, 0.02 * s], 'shin_r');
    this.joint('foot_r', 'shin_r', [-hipW, 0.07 * s, 0.01 * s], 'foot_r');

    // Optional custom extra joints (dual heads, extra arms, cages, bells)
    if (Array.isArray(opts.extraJoints)) {
      for (const ej of opts.extraJoints) {
        const basePos = ej.world ? ej.world : this.pos(ej.parent, ej.offset || [0, 0, 0]);
        this.joint(ej.name, ej.parent, basePos, ej.role || 'extra');
      }
    }
  }

  // Raw faceted geometry ingest (converts any BufferGeometry to hard-creased flat PSX faces)
  addGeo(jointName, matName, geo, tint = [1, 1, 1]) {
    if (!this.boneMap.has(jointName)) throw new Error(`Unknown joint: ${jointName}`);
    const matIdx = MATERIALS.indexOf(matName);
    if (matIdx < 0) throw new Error(`Unknown material: ${matName}. Valid: ${MATERIALS.join(', ')}`);

    const nonIdx = geo.index ? geo.toNonIndexed() : geo;
    nonIdx.computeVertexNormals();
    const posAttr = nonIdx.attributes.position;
    const uvAttr = nonIdx.attributes.uv;
    const positions = [];
    const uvs = [];
    const indices = [];

    for (let i = 0; i < posAttr.count; i += 3) {
      const a = new THREE.Vector3().fromBufferAttribute(posAttr, i);
      const b = new THREE.Vector3().fromBufferAttribute(posAttr, i + 1);
      const c = new THREE.Vector3().fromBufferAttribute(posAttr, i + 2);
      const area2 = b.clone().sub(a).cross(c.clone().sub(a)).lengthSq();
      if (area2 < 1e-14) continue;
      const base = positions.length / 3;
      positions.push(a.x, a.y, a.z, b.x, b.y, b.z, c.x, c.y, c.z);
      for (let k = 0; k < 3; k++) {
        const u = uvAttr ? uvAttr.getX(i + k) : ((k === 1) ? 1 : 0);
        const v = uvAttr ? uvAttr.getY(i + k) : ((k === 2) ? 1 : 0);
        uvs.push(u, v);
      }
      indices.push(base, base + 1, base + 2);
    }

    if (indices.length > 0) {
      this.pieces.push({ joint: jointName, matIdx, positions, uvs, indices, tint });
    }
    return this;
  }

  // Chiseled angular box
  box(joint, mat, center, size, rot = [0, 0, 0], tint = [1, 1, 1]) {
    const g = new THREE.BoxGeometry(size[0], size[1], size[2]);
    if (rot[0] || rot[1] || rot[2]) g.applyMatrix4(new THREE.Matrix4().makeRotationFromEuler(new THREE.Euler(...rot)));
    g.translate(center[0], center[1], center[2]);
    return this.addGeo(joint, mat, g, tint);
  }

  // Tapered 4-8 sided faceted limb/rod between p0 and p1
  limb(joint, mat, p0, p1, r0, r1 = r0, sides = 6, tint = [1, 1, 1]) {
    const a = V3(p0), b = V3(p1), d = b.clone().sub(a);
    const len = d.length();
    if (len < 1e-5) return this;
    const segs = Math.max(3, Math.min(8, Math.round(sides)));
    const g = new THREE.CylinderGeometry(Math.max(0.001, r1), Math.max(0.001, r0), len, segs, 1);
    const q = new THREE.Quaternion().setFromUnitVectors(new THREE.Vector3(0, 1, 0), d.normalize());
    g.applyQuaternion(q);
    const mid = a.add(b).multiplyScalar(0.5);
    g.translate(mid.x, mid.y, mid.z);
    return this.addGeo(joint, mat, g, tint);
  }

  // Faceted prism/cylinder/cone/octahedron centered at `center`
  prism(joint, mat, center, rBottom, rTop, height, sides = 6, rot = [0, 0, 0], tint = [1, 1, 1]) {
    const segs = Math.max(3, Math.min(8, Math.round(sides)));
    const g = new THREE.CylinderGeometry(Math.max(0.001, rTop), Math.max(0.001, rBottom), height, segs, 1);
    if (rot[0] || rot[1] || rot[2]) g.applyMatrix4(new THREE.Matrix4().makeRotationFromEuler(new THREE.Euler(...rot)));
    g.translate(center[0], center[1], center[2]);
    return this.addGeo(joint, mat, g, tint);
  }

  // Multi-ring faceted loft: rings = [[y, rx, rz, cx=0, cz=0], ...] in world coordinates
  loft(joint, mat, rings, sides = 6, capStart = true, capEnd = true, tint = [1, 1, 1]) {
    if (!rings || rings.length < 2) return this;
    const n = Math.max(3, Math.min(8, Math.round(sides)));
    const loops = rings.map(([y, rx, rz, cx = 0, cz = 0]) =>
      Array.from({ length: n }, (_, i) => {
        const a = (i / n) * Math.PI * 2;
        return [cx + Math.sin(a) * rx, y, cz + Math.cos(a) * rz];
      })
    );
    const pos = [];
    const uv = [];
    const pushTri = (p0, p1, p2, uv0, uv1, uv2) => {
      pos.push(...p0, ...p1, ...p2);
      uv.push(...uv0, ...uv1, ...uv2);
    };
    for (let r = 0; r < loops.length - 1; r++) {
      const v0 = r / (loops.length - 1);
      const v1 = (r + 1) / (loops.length - 1);
      for (let i = 0; i < n; i++) {
        const j = (i + 1) % n;
        const u0 = i / n, u1 = (i + 1) / n;
        const a = loops[r][i], b = loops[r][j], c = loops[r + 1][j], d = loops[r + 1][i];
        pushTri(a, b, c, [u0, v0], [u1, v0], [u1, v1]);
        pushTri(a, c, d, [u0, v0], [u1, v1], [u0, v1]);
      }
    }
    if (capStart) {
      const r0 = rings[0];
      const ctr = [r0[3] ?? 0, r0[0], r0[4] ?? 0];
      for (let i = 0; i < n; i++) {
        const j = (i + 1) % n;
        pushTri(ctr, loops[0][j], loops[0][i], [0.5, 0.5], [1, 0], [0, 0]);
      }
    }
    if (capEnd) {
      const rL = rings[rings.length - 1];
      const ctr = [rL[3] ?? 0, rL[0], rL[4] ?? 0];
      const top = loops[loops.length - 1];
      for (let i = 0; i < n; i++) {
        const j = (i + 1) % n;
        pushTri(ctr, top[i], top[j], [0.5, 0.5], [0, 1], [1, 1]);
      }
    }
    const g = new THREE.BufferGeometry();
    g.setAttribute('position', new THREE.Float32BufferAttribute(pos, 3));
    g.setAttribute('uv', new THREE.Float32BufferAttribute(uv, 2));
    return this.addGeo(joint, mat, g, tint);
  }

  // Sharp chiseled blade from base -> tip
  blade(joint, mat, base, tip, width = 0.08, thickness = 0.014, curve = 0.0, tint = [1, 1, 1]) {
    const a = V3(base), b = V3(tip);
    const dir = b.clone().sub(a);
    const len = dir.length();
    if (len < 1e-4) return this;
    const fwd = dir.clone().normalize();
    const ref = Math.abs(fwd.y) < 0.9 ? new THREE.Vector3(0, 1, 0) : new THREE.Vector3(1, 0, 0);
    const right = new THREE.Vector3().crossVectors(fwd, ref).normalize();
    const up = new THREE.Vector3().crossVectors(right, fwd).normalize();

    const segs = 3;
    const pos = [];
    const uv = [];
    const ringAt = (t) => {
      const w = width * (1 - 0.72 * t * t);
      const th = thickness * (1 - 0.8 * t);
      const cOff = curve * Math.sin(t * Math.PI) * len;
      const c = a.clone().addScaledVector(fwd, len * t).addScaledVector(right, cOff);
      return [
        c.clone().addScaledVector(right, w * 0.5).toArray(),
        c.clone().addScaledVector(up, th * 0.5).toArray(),
        c.clone().addScaledVector(right, -w * 0.5).toArray(),
        c.clone().addScaledVector(up, -th * 0.5).toArray(),
      ];
    };
    const rings = [];
    for (let s = 0; s <= segs; s++) rings.push(ringAt(s / segs));
    const tipPt = b.toArray();
    for (let s = 0; s < segs; s++) {
      for (let i = 0; i < 4; i++) {
        const j = (i + 1) % 4;
        const p0 = rings[s][i], p1 = rings[s][j], p2 = rings[s + 1][j], p3 = rings[s + 1][i];
        pos.push(...p0, ...p1, ...p2, ...p0, ...p2, ...p3);
        uv.push(i / 4, s / segs, (i + 1) / 4, s / segs, (i + 1) / 4, (s + 1) / segs,
                i / 4, s / segs, (i + 1) / 4, (s + 1) / segs, i / 4, (s + 1) / segs);
      }
    }
    for (let i = 0; i < 4; i++) {
      const j = (i + 1) % 4;
      pos.push(...rings[segs][i], ...rings[segs][j], ...tipPt);
      uv.push(i / 4, 1, (i + 1) / 4, 1, 0.5, 1);
    }
    const g = new THREE.BufferGeometry();
    g.setAttribute('position', new THREE.Float32BufferAttribute(pos, 3));
    g.setAttribute('uv', new THREE.Float32BufferAttribute(uv, 2));
    return this.addGeo(joint, mat, g, tint);
  }

  // Open ribbed cage / reliquary / lantern frame
  cage(joint, mat, center, rx, ry, rz, bars = 6, barR = 0.011, tint = [1, 1, 1]) {
    const [cx, cy, cz] = center;
    // Top & bottom rings
    for (const sy of [-1, 1]) {
      const y = cy + sy * ry;
      for (let i = 0; i < bars; i++) {
        const a0 = (i / bars) * Math.PI * 2;
        const a1 = ((i + 1) / bars) * Math.PI * 2;
        const p0 = [cx + Math.sin(a0) * rx * 0.72, y, cz + Math.cos(a0) * rz * 0.72];
        const p1 = [cx + Math.sin(a1) * rx * 0.72, y, cz + Math.cos(a1) * rz * 0.72];
        this.limb(joint, mat, p0, p1, barR, barR, 4, tint);
      }
    }
    // Curved vertical ribs (2 segments each for gothic swell)
    for (let i = 0; i < bars; i++) {
      const a = (i / bars) * Math.PI * 2;
      const sn = Math.sin(a), cs = Math.cos(a);
      const bot = [cx + sn * rx * 0.72, cy - ry, cz + cs * rz * 0.72];
      const mid = [cx + sn * rx, cy, cz + cs * rz];
      const top = [cx + sn * rx * 0.72, cy + ry, cz + cs * rz * 0.72];
      this.limb(joint, mat, bot, mid, barR, barR * 1.1, 4, tint);
      this.limb(joint, mat, mid, top, barR * 1.1, barR, 4, tint);
    }
    return this;
  }

  // Flared gothic bell with clapper
  bell(joint, mat, base, rBottom = 0.14, rTop = 0.045, height = 0.22, sides = 7, tint = [1, 1, 1]) {
    const [bx, by, bz] = base;
    this.loft(joint, mat, [
      [by, rBottom, rBottom, bx, bz],
      [by + height * 0.22, rBottom * 0.76, rBottom * 0.76, bx, bz],
      [by + height * 0.75, rTop * 1.18, rTop * 1.18, bx, bz],
      [by + height, rTop, rTop, bx, bz],
    ], sides, false, true, tint);
    this.limb(joint, 'iron', [bx, by + height * 0.7, bz], [bx, by - height * 0.12, bz], 0.012, 0.022, 5, tint);
    return this;
  }

  // Tattered ribbon / shroud / suture strip along 3D polyline
  ribbon(joint, mat, points, width = 0.06, thickness = 0.01, tint = [1, 1, 1]) {
    if (!points || points.length < 2) return this;
    for (let i = 0; i < points.length - 1; i++) {
      const a = V3(points[i]), b = V3(points[i + 1]);
      const d = b.clone().sub(a);
      const len = d.length();
      if (len < 1e-4) continue;
      const mid = a.clone().add(b).multiplyScalar(0.5);
      const t = i / (points.length - 1);
      const w = width * (1 - 0.35 * t);
      const g = new THREE.BoxGeometry(w, len, thickness);
      const q = new THREE.Quaternion().setFromUnitVectors(new THREE.Vector3(0, 1, 0), d.normalize());
      g.applyQuaternion(q);
      g.translate(mid.x, mid.y, mid.z);
      this.addGeo(joint, mat, g, tint);
    }
    return this;
  }

  // Curved bone horn / hook / spike
  horn(joint, mat, base, dir, length = 0.22, rBase = 0.026, curl = 0.35, segs = 4, sides = 5, tint = [1, 1, 1]) {
    let cur = V3(base);
    let d = V3(dir).normalize();
    const up = Math.abs(d.y) < 0.9 ? new THREE.Vector3(0, 1, 0) : new THREE.Vector3(1, 0, 0);
    const axis = new THREE.Vector3().crossVectors(d, up).normalize();
    const step = length / segs;
    for (let i = 0; i < segs; i++) {
      const r0 = rBase * (1 - i / segs);
      const r1 = Math.max(0.003, rBase * (1 - (i + 1) / segs));
      const next = cur.clone().addScaledVector(d, step);
      this.limb(joint, mat, cur.toArray(), next.toArray(), r0, r1, sides, tint);
      cur = next;
      d.applyAxisAngle(axis, curl / segs).normalize();
    }
    return this;
  }

  // Surgical specimen phial / jar with brass caps and glowing/teal interior
  phial(joint, mat, center, radius = 0.045, height = 0.16, rot = [0, 0, 0], liquidMat = 'teal') {
    this.prism(joint, mat, center, radius, radius, height, 6, rot);
    this.prism(joint, liquidMat, center, radius * 0.72, radius * 0.72, height * 0.68, 6, rot);
    const capOff = new THREE.Vector3(0, height * 0.54, 0).applyEuler(new THREE.Euler(...rot));
    this.prism(joint, 'brass', [center[0] + capOff.x, center[1] + capOff.y, center[2] + capOff.z], radius * 1.12, radius * 0.95, height * 0.14, 6, rot);
    this.prism(joint, 'brass', [center[0] - capOff.x, center[1] - capOff.y, center[2] - capOff.z], radius * 0.95, radius * 1.12, height * 0.12, 6, rot);
    return this;
  }

  // Draped faceted veil / apron / tabard hanging down from topCenter
  veil(joint, mat, topCenter, widthTop = 0.24, widthBottom = 0.34, height = 0.55, depth = 0.06, tint = [1, 1, 1]) {
    const [tx, ty, tz] = topCenter;
    this.loft(joint, mat, [
      [ty - height, widthBottom * 0.5, depth * 0.5, tx, tz + depth * 0.2],
      [ty - height * 0.45, (widthTop + widthBottom) * 0.26, depth * 0.45, tx, tz + depth * 0.1],
      [ty, widthTop * 0.5, depth * 0.35, tx, tz],
    ], 4, false, true, tint);
    return this;
  }

  // Optional PSX/Saturn humanoid base anatomy on the T-pose skeleton
  addHumanoidBase(opts = {}) {
    const s = this.targetHeight / 1.85;
    const coat = opts.coat || 'oxblood';
    const skin = opts.skin || 'linen';
    const trim = opts.trim || 'brass';
    const boot = opts.boot || 'iron';
    const bulk = opts.bulk ?? 1.0;

    const pPelvis = this.pos('pelvis');
    const pSpine = this.pos('spine');
    const pChest = this.pos('chest');
    const pNeck = this.pos('neck');
    const pHead = this.pos('head');

    // Pelvis & Torso loft
    this.loft('pelvis', coat, [
      [pPelvis[1] - 0.08 * s, 0.15 * s * bulk, 0.11 * s * bulk, 0, 0],
      [pPelvis[1] + 0.08 * s, 0.14 * s * bulk, 0.10 * s * bulk, 0, 0],
    ], 6);
    this.loft('spine', coat, [
      [pSpine[1] - 0.10 * s, 0.13 * s * bulk, 0.10 * s * bulk, 0, pSpine[2]],
      [pChest[1] - 0.05 * s, 0.16 * s * bulk, 0.12 * s * bulk, 0, pChest[2]],
    ], 6);
    this.loft('chest', coat, [
      [pChest[1] - 0.05 * s, 0.16 * s * bulk, 0.12 * s * bulk, 0, pChest[2]],
      [pChest[1] + 0.14 * s, 0.21 * s * bulk, 0.14 * s * bulk, 0, pChest[2]],
      [pNeck[1], 0.11 * s * bulk, 0.09 * s * bulk, 0, pNeck[2]],
    ], 6);

    // Neck & Chiseled Head
    this.limb('neck', skin, [pNeck[0], pNeck[1] - 0.02 * s, pNeck[2]], [pHead[0], pHead[1] - 0.04 * s, pHead[2]], 0.055 * s, 0.05 * s, 6);
    if (opts.includeHead !== false) {
      this.loft('head', skin, [
        [pHead[1] - 0.09 * s, 0.075 * s, 0.085 * s, pHead[0], pHead[2]],
        [pHead[1] + 0.01 * s, 0.095 * s, 0.11 * s, pHead[0], pHead[2]],
        [pHead[1] + 0.12 * s, 0.085 * s, 0.095 * s, pHead[0], pHead[2]],
        [pHead[1] + 0.16 * s, 0.045 * s, 0.05 * s, pHead[0], pHead[2]],
      ], 6);
    }

    // Arms in strict T-pose
    for (const side of ['l', 'r']) {
      const sh = this.pos(`shoulder_${side}`);
      const ua = this.pos(`upper_arm_${side}`);
      const fa = this.pos(`forearm_${side}`);
      const ha = this.pos(`hand_${side}`);
      const wp = this.pos(`weapon_${side}`);
      this.limb(`shoulder_${side}`, trim, sh, ua, 0.075 * s * bulk, 0.068 * s * bulk, 6);
      this.limb(`upper_arm_${side}`, coat, ua, fa, 0.062 * s * bulk, 0.050 * s * bulk, 6);
      this.limb(`forearm_${side}`, coat, fa, ha, 0.048 * s * bulk, 0.038 * s * bulk, 6);
      this.limb(`hand_${side}`, skin, ha, wp, 0.036 * s * bulk, 0.026 * s * bulk, 5);
    }

    // Legs
    for (const side of ['l', 'r']) {
      const th = this.pos(`thigh_${side}`);
      const kn = this.pos(`shin_${side}`);
      const ft = this.pos(`foot_${side}`);
      this.limb(`thigh_${side}`, coat, th, kn, 0.084 * s * bulk, 0.062 * s * bulk, 6);
      this.limb(`shin_${side}`, boot, kn, ft, 0.058 * s * bulk, 0.044 * s * bulk, 6);
      this.box(`foot_${side}`, boot, [ft[0], ft[1] * 0.5, ft[2] + 0.04 * s], [0.095 * s * bulk, 0.07 * s, 0.21 * s]);
    }

    return this;
  }

  // Merge all faceted pieces into one indexed THREE.SkinnedMesh with Gouraud crevice AO
  build() {
    if (this.pieces.length === 0) throw new Error(`${this.name}: no geometry pieces added`);
    const pos = [], norm = [], uv = [], col = [], skinIdx = [], skinWt = [], indices = [];

    // Compute overall bounds first for height-based Gouraud AO
    let minY = Infinity, maxY = -Infinity;
    for (const pc of this.pieces) {
      for (let i = 1; i < pc.positions.length; i += 3) {
        if (pc.positions[i] < minY) minY = pc.positions[i];
        if (pc.positions[i] > maxY) maxY = pc.positions[i];
      }
    }
    const spanY = Math.max(0.01, maxY - minY);

    for (const pc of this.pieces) {
      const jIdx = this.boneMap.get(pc.joint).index;
      const base = pos.length / 3;
      const p = pc.positions;
      const u = pc.uvs;

      for (let i = 0; i < pc.indices.length; i += 3) {
        const i0 = pc.indices[i] * 3, i1 = pc.indices[i + 1] * 3, i2 = pc.indices[i + 2] * 3;
        const a = new THREE.Vector3(p[i0], p[i0 + 1], p[i0 + 2]);
        const b = new THREE.Vector3(p[i1], p[i1 + 1], p[i1 + 2]);
        const c = new THREE.Vector3(p[i2], p[i2 + 1], p[i2 + 2]);
        const fn = b.clone().sub(a).cross(c.clone().sub(a)).normalize();
        if (!Number.isFinite(fn.x)) continue;

        const triBase = pos.length / 3;
        const verts = [a, b, c];
        const vIndices = [pc.indices[i], pc.indices[i + 1], pc.indices[i + 2]];

        for (let k = 0; k < 3; k++) {
          const v = verts[k];
          pos.push(v.x, v.y, v.z);
          norm.push(fn.x, fn.y, fn.z);
          const [au, av] = atlasUV(pc.matIdx, u[vIndices[k] * 2], u[vIndices[k] * 2 + 1]);
          uv.push(au, av);

          // PSX Gouraud vertex shading: subtle crevice darkening on underside/inner core + vertical gradient
          const hFrac = (v.y - minY) / spanY;
          const upBias = 0.84 + 0.16 * Math.max(-1, Math.min(1, fn.y * 0.6 + 0.4));
          const rad = Math.hypot(v.x, v.z);
          const coreAO = 0.80 + 0.20 * Math.min(1, rad / 0.16);
          const ao = Math.max(0.55, Math.min(1.0, (0.76 + 0.24 * hFrac) * upBias * coreAO));
          col.push(pc.tint[0] * ao, pc.tint[1] * ao, pc.tint[2] * ao);

          skinIdx.push(jIdx, 0, 0, 0);
          skinWt.push(1, 0, 0, 0);
        }
        indices.push(triBase, triBase + 1, triBase + 2);
      }
    }

    const triangles = indices.length / 3;
    if (triangles > 5000) {
      throw new Error(`${this.name}: ${triangles} triangles exceeds hard 5,000 cap`);
    }

    const geo = new THREE.BufferGeometry();
    geo.setAttribute('position', new THREE.Float32BufferAttribute(pos, 3));
    geo.setAttribute('normal', new THREE.Float32BufferAttribute(norm, 3));
    geo.setAttribute('uv', new THREE.Float32BufferAttribute(uv, 2));
    geo.setAttribute('color', new THREE.Float32BufferAttribute(col, 3));
    geo.setAttribute('skinIndex', new THREE.Uint16BufferAttribute(skinIdx, 4));
    geo.setAttribute('skinWeight', new THREE.Float32BufferAttribute(skinWt, 4));
    geo.setIndex(indices);
    geo.computeBoundingBox();

    const mat = new THREE.MeshStandardMaterial({
      name: 'VesperPSXAtlas',
      vertexColors: true,
      roughness: 0.86,
      metalness: 0.14,
      side: THREE.DoubleSide,
    });

    const mesh = new THREE.SkinnedMesh(geo, mat);
    mesh.name = this.name;
    const rootBone = this.boneMap.get('root').bone;
    mesh.add(rootBone);
    mesh.updateMatrixWorld(true);
    const skeleton = new THREE.Skeleton(this.bones.map((b) => b.bone));
    mesh.bind(skeleton);

    const bb = geo.boundingBox;
    return {
      name: this.name,
      mesh,
      skeleton,
      bones: this.bones,
      boneMap: this.boneMap,
      rigMeta: this.rigMeta,
      triangles,
      bounds: {
        min: bb.min.toArray(),
        max: bb.max.toArray(),
        size: bb.getSize(new THREE.Vector3()).toArray(),
      },
      atlasPng: buildPsxAtlasPng(),
    };
  }
}

export function createHumanoidRig(opts = {}) {
  return new PsxBuilder(opts);
}

// ---------------------------------------------------------------------------
// 3. T-Posed Rigged glTF 2.0 Binary (.glb) Exporter (Self-Contained NEAREST Atlas)
// ---------------------------------------------------------------------------
function embedAtlasInGlb(glbArrayBuffer, pngBuffer) {
  const buf = Buffer.from(glbArrayBuffer);
  const jsonLen = buf.readUInt32LE(12);
  const json = JSON.parse(buf.subarray(20, 20 + jsonLen).toString('utf8'));
  const binHeaderStart = 20 + jsonLen;
  const binLen = buf.readUInt32LE(binHeaderStart);
  const binData = buf.subarray(binHeaderStart + 8, binHeaderStart + 8 + binLen);

  // Append PNG to BIN chunk (4-byte aligned)
  const padBefore = (4 - (binData.length % 4)) % 4;
  const pngOffset = binData.length + padBefore;
  const padAfter = (4 - (pngBuffer.length % 4)) % 4;
  const newBin = Buffer.concat([binData, Buffer.alloc(padBefore), pngBuffer, Buffer.alloc(padAfter)]);

  json.buffers[0].byteLength = newBin.length;
  const bvIndex = json.bufferViews.length;
  json.bufferViews.push({
    buffer: 0,
    byteOffset: pngOffset,
    byteLength: pngBuffer.length,
  });

  json.images = [{ bufferView: bvIndex, mimeType: 'image/png', name: 'vesper_psx_atlas' }];
  json.samplers = [{ magFilter: 9728, minFilter: 9728, wrapS: 33071, wrapT: 33071 }]; // NEAREST
  json.textures = [{ sampler: 0, source: 0 }];

  if (json.materials && json.materials.length > 0) {
    const m = json.materials[0];
    m.pbrMetallicRoughness = m.pbrMetallicRoughness || {};
    m.pbrMetallicRoughness.baseColorTexture = { index: 0 };
  }

  // Ensure explicit translations on all skin joints for clean engine/Blender import
  if (json.skins && json.skins[0]) {
    for (const jNode of json.skins[0].joints) {
      if (json.nodes[jNode] && !json.nodes[jNode].translation) {
        json.nodes[jNode].translation = [0, 0, 0];
      }
    }
  }

  const newJsonBuf = Buffer.from(JSON.stringify(json), 'utf8');
  const jsonPad = Buffer.alloc((4 - (newJsonBuf.length % 4)) % 4, 0x20);
  const totalLen = 12 + 8 + newJsonBuf.length + jsonPad.length + 8 + newBin.length;

  const header = Buffer.alloc(12);
  header.writeUInt32LE(0x46546c67, 0); // 'glTF'
  header.writeUInt32LE(2, 4);          // version 2
  header.writeUInt32LE(totalLen, 8);

  const jsonChunkHdr = Buffer.alloc(8);
  jsonChunkHdr.writeUInt32LE(newJsonBuf.length + jsonPad.length, 0);
  jsonChunkHdr.writeUInt32LE(0x4e4f534a, 4); // 'JSON'

  const binChunkHdr = Buffer.alloc(8);
  binChunkHdr.writeUInt32LE(newBin.length, 0);
  binChunkHdr.writeUInt32LE(0x004e4942, 4); // 'BIN\0'

  return Buffer.concat([header, jsonChunkHdr, newJsonBuf, jsonPad, binChunkHdr, newBin]);
}

function resetToTPose(buildResult) {
  for (const b of buildResult.bones) {
    b.bone.position.copy(b.restPos);
    b.bone.rotation.set(0, 0, 0);
    b.bone.scale.set(1, 1, 1);
  }
  buildResult.mesh.updateMatrixWorld(true);
  buildResult.skeleton.update();
}

export async function exportRiggedGLB(buildResult, outPath) {
  resetToTPose(buildResult);
  const exporter = new GLTFExporter();
  const scene = new THREE.Scene();
  scene.name = buildResult.name;
  scene.add(buildResult.mesh);

  const rawBytes = await exporter.parseAsync(scene, { binary: true, onlyVisible: false });
  const finalGlb = embedAtlasInGlb(rawBytes, buildResult.atlasPng);
  mkdirSync(dirname(outPath), { recursive: true });
  writeFileSync(outPath, finalGlb);
  scene.remove(buildResult.mesh);

  return {
    path: outPath,
    bytes: finalGlb.length,
    triangles: buildResult.triangles,
    joints: buildResult.bones.length,
    bounds: buildResult.bounds,
  };
}

// ---------------------------------------------------------------------------
// 4. Fully Animated Quake 3 IDP3 v15 (.md3) Exporter (60 Baked Frames + 3 Tags)
// ---------------------------------------------------------------------------
export const ANIM_CLIPS = [
  { name: 'idle',   firstFrame: 0,  numFrames: 12, loopFrames: 12, fps: 12 },
  { name: 'walk',   firstFrame: 12, numFrames: 12, loopFrames: 12, fps: 12 },
  { name: 'attack', firstFrame: 24, numFrames: 12, loopFrames: 0,  fps: 12 },
  { name: 'guard',  firstFrame: 36, numFrames: 12, loopFrames: 12, fps: 12 },
  { name: 'death',  firstFrame: 48, numFrames: 12, loopFrames: 0,  fps: 12 },
];

function setPose(boneMap, clipName, u, profile) {
  // u in [0, 1) within clip
  const tau = Math.PI * 2;
  const s1 = Math.sin(u * tau);
  const c1 = Math.cos(u * tau);
  const s2 = Math.sin(u * tau * 2);
  const style = profile.style || 'duelist'; // skirmisher | ranged | duelist | brute | boss
  const hunch = profile.hunch ?? (style === 'skirmisher' ? 0.16 : style === 'brute' ? 0.12 : 0.06);

  const rot = (name, x, y, z) => {
    const e = boneMap.get(name);
    if (e) e.bone.rotation.set(x, y, z);
  };
  const shiftY = (name, dy) => {
    const e = boneMap.get(name);
    if (e) e.bone.position.y = e.restPos.y + dy;
  };
  const scaleBone = (name, sc) => {
    const e = boneMap.get(name);
    if (e) e.bone.scale.setScalar(sc);
  };

  // Reset all bones first
  for (const e of boneMap.values()) {
    e.bone.position.copy(e.restPos);
    e.bone.rotation.set(0, 0, 0);
    e.bone.scale.set(1, 1, 1);
  }

  // Base combat arm-drop from T-pose (arms along ±X rotate down around Z)
  const dropL = -1.12;
  const dropR = 1.12;

  if (clipName === 'idle') {
    const breathe = 0.5 - 0.5 * c1;
    shiftY('pelvis', -0.025 * breathe);
    rot('spine', hunch + 0.05 * breathe, 0.04 * s1, 0.03 * s1);
    rot('chest', 0.06 * breathe, -0.05 * s1, 0);
    rot('head', -0.06 * breathe + 0.08 * s2, 0.14 * s1, 0.06 * s1);
    rot('jaw', 0.12 * breathe, 0, 0);
    rot('upper_arm_l', 0.18 + 0.08 * s1, 0.12, dropL + 0.10 * breathe);
    rot('forearm_l', 0.35, 0.25, -0.18);
    rot('upper_arm_r', 0.28 - 0.08 * s1, -0.15, dropR - 0.12 * breathe);
    rot('forearm_r', 0.48, -0.22, 0.22);
    rot('thigh_l', -0.06, 0, 0.04);
    rot('shin_l', 0.10, 0, 0);
    rot('thigh_r', 0.04, 0, -0.04);
    rot('shin_r', 0.06, 0, 0);
    scaleBone('weakpoint', 1.0 + 0.14 * breathe);
  } else if (clipName === 'walk') {
    const stride = style === 'brute' ? 0.42 : style === 'skirmisher' ? 0.62 : 0.50;
    const bob = Math.abs(s1) * 0.045;
    shiftY('pelvis', -0.04 + bob);
    rot('pelvis', 0.04, 0.14 * s1, 0.05 * s1);
    rot('spine', hunch + 0.08, -0.16 * s1, -0.04 * s1);
    rot('chest', 0.05, -0.14 * s1, 0);
    rot('head', -0.08 + 0.05 * s2, 0.08 * s1, 0);
    rot('thigh_l', stride * s1, 0, 0.03);
    rot('shin_l', Math.max(0, -stride * 1.15 * s1) + 0.10, 0, 0);
    rot('thigh_r', -stride * s1, 0, -0.03);
    rot('shin_r', Math.max(0, stride * 1.15 * s1) + 0.10, 0, 0);
    rot('upper_arm_l', -stride * 0.65 * s1 + 0.15, 0.10, dropL);
    rot('forearm_l', 0.42, 0.18, -0.15);
    rot('upper_arm_r', stride * 0.65 * s1 + 0.22, -0.12, dropR);
    rot('forearm_r', 0.55, -0.18, 0.18);
    scaleBone('weakpoint', 1.0 + 0.08 * Math.abs(s1));
  } else if (clipName === 'attack') {
    // Windup (0..0.42) -> Strike (0.42..0.68) -> Recovery (0.68..1.0)
    let swing = 0;
    if (u < 0.42) {
      swing = -Math.sin((u / 0.42) * (Math.PI / 2)); // windup (-1)
    } else if (u < 0.68) {
      const k = (u - 0.42) / 0.26;
      swing = -1 + 2.2 * Math.sin(k * (Math.PI / 2)); // strike (+1.2)
    } else {
      const k = (u - 0.68) / 0.32;
      swing = 1.2 * (1 - k);
    }
    const power = style === 'brute' || style === 'boss' ? 1.25 : 1.0;
    shiftY('pelvis', -0.06 * Math.abs(swing));
    rot('spine', hunch + 0.22 * swing, -0.35 * swing, 0.08 * swing);
    rot('chest', 0.18 * swing, -0.40 * swing, 0);
    rot('head', -0.14 * swing, 0.22 * swing, 0);
    rot('jaw', 0.38 * Math.max(0, swing), 0, 0);

    if (style === 'ranged') {
      // Aim & recoil
      rot('upper_arm_r', 0.85 - 0.35 * swing, -0.25, dropR * 0.45);
      rot('forearm_r', 0.30 + 0.25 * swing, -0.20, 0.15);
      rot('upper_arm_l', 0.72 - 0.25 * swing, 0.35, dropL * 0.55);
      rot('forearm_l', 0.45, 0.35, -0.20);
    } else if (style === 'brute' || style === 'boss') {
      // Overhead / wide two-handed slam
      rot('upper_arm_r', -0.95 * swing * power + 0.35, -0.30 * swing, dropR * (0.35 + 0.45 * Math.max(0, swing)));
      rot('forearm_r', 0.65 - 0.35 * swing, -0.15, 0.15);
      rot('upper_arm_l', -0.75 * swing * power + 0.25, 0.25 * swing, dropL * (0.45 + 0.40 * Math.max(0, swing)));
      rot('forearm_l', 0.55 - 0.25 * swing, 0.15, -0.15);
    } else {
      // Skirmisher / Duelist lunge slash
      rot('upper_arm_r', -0.85 * swing + 0.30, -0.55 * swing, dropR * 0.55);
      rot('forearm_r', 0.55 - 0.30 * swing, -0.35 * swing, 0.20);
      rot('upper_arm_l', 0.35 * swing + 0.20, 0.25, dropL * 0.85);
      rot('forearm_l', 0.50, 0.20, -0.15);
    }
    rot('thigh_l', -0.22 * Math.max(0, swing), 0, 0.08);
    rot('shin_l', 0.28 * Math.max(0, swing), 0, 0);
    rot('thigh_r', 0.18 * Math.max(0, swing), 0, -0.08);
    rot('shin_r', 0.15, 0, 0);
    // Weakpoint flares open during windup & strike
    scaleBone('weakpoint', 1.0 + 0.28 * Math.abs(swing));
  } else if (clipName === 'guard') {
    const brace = 0.7 + 0.3 * Math.sin(u * Math.PI);
    shiftY('pelvis', -0.10 * brace);
    rot('spine', hunch + 0.16 * brace, 0.22 * brace, 0);
    rot('chest', 0.10 * brace, 0.18 * brace, 0);
    rot('head', -0.18 * brace, -0.18 * brace, 0);
    rot('upper_arm_r', 0.72 * brace, 0.55 * brace, dropR * 0.55);
    rot('forearm_r', 1.05 * brace, 0.45 * brace, 0.35);
    rot('upper_arm_l', 0.65 * brace, -0.45 * brace, dropL * 0.62);
    rot('forearm_l', 0.95 * brace, -0.35 * brace, -0.30);
    rot('thigh_l', -0.32 * brace, 0, 0.12);
    rot('shin_l', 0.52 * brace, 0, 0);
    rot('thigh_r', -0.22 * brace, 0, -0.12);
    rot('shin_r', 0.42 * brace, 0, 0);
    scaleBone('weakpoint', 0.85);
  } else if (clipName === 'death') {
    const p = Math.min(1, u * 1.12);
    const ease = p * p * (3 - 2 * p);
    const pelvisDrop = (boneMap.get('pelvis')?.restPos.y ?? 0.9) * 0.78 * ease;
    shiftY('pelvis', -pelvisDrop);
    rot('pelvis', -1.32 * ease, 0.22 * ease, 0.18 * ease);
    rot('spine', -0.28 * ease, 0.12 * ease, 0.14 * ease);
    rot('chest', -0.22 * ease, -0.10 * ease, 0.12 * ease);
    rot('head', -0.45 * ease, 0.30 * ease, 0.25 * ease);
    rot('jaw', 0.55 * ease, 0, 0);
    rot('upper_arm_l', -0.45 * ease, 0.35 * ease, dropL * (1 - 0.55 * ease));
    rot('forearm_l', 0.35 * ease, 0, 0);
    rot('upper_arm_r', -0.55 * ease, -0.30 * ease, dropR * (1 - 0.50 * ease));
    rot('forearm_r', 0.40 * ease, 0, 0);
    rot('thigh_l', 0.55 * ease, 0, 0.18 * ease);
    rot('shin_l', 0.95 * ease, 0, 0);
    rot('thigh_r', 0.42 * ease, 0, -0.22 * ease);
    rot('shin_r', 0.85 * ease, 0, 0);
    scaleBone('weakpoint', Math.max(0.4, 1.0 - 0.5 * ease));
  }
}

// Convert Three.js Y-up metres -> Quake 3 Z-up units (32 Q3 units per metre)
const Q3_SCALE = 32.0;
function toQ3Pos(v) {
  return [v.z * Q3_SCALE, -v.x * Q3_SCALE, v.y * Q3_SCALE];
}
function toQ3Dir(v) {
  const q = new THREE.Vector3(v.z, -v.x, v.y);
  const len = q.length();
  return len > 1e-8 ? q.divideScalar(len) : new THREE.Vector3(1, 0, 0);
}
function encodeMd3Normal(nx, ny, nz) {
  const len = Math.hypot(nx, ny, nz) || 1;
  const x = nx / len, y = ny / len, z = Math.max(-1, Math.min(1, nz / len));
  const lat = Math.round((Math.acos(z) * 255) / (2 * Math.PI)) & 0xff;
  const lng = Math.round(((Math.atan2(y, x) + 2 * Math.PI) % (2 * Math.PI)) * 255 / (2 * Math.PI)) & 0xff;
  return (lat << 8) | lng;
}
function writeFixedStr(buf, offset, str, maxLen) {
  buf.fill(0, offset, offset + maxLen);
  const bytes = Buffer.from(str.slice(0, maxLen - 1), 'ascii');
  bytes.copy(buf, offset);
}

export function exportAnimatedMD3(buildResult, outPath, animProfile = {}) {
  const { mesh, skeleton, boneMap, name } = buildResult;
  const geo = mesh.geometry;
  const posAttr = geo.attributes.position;
  const normAttr = geo.attributes.normal;
  const uvAttr = geo.attributes.uv;
  const skinIdxAttr = geo.attributes.skinIndex;
  const idxAttr = geo.index;

  const numVerts = posAttr.count;
  const numTris = idxAttr.count / 3;
  const numFrames = 60;
  const tagSpecs = [
    { tag: 'tag_head',      bone: 'head' },
    { tag: 'tag_weapon',    bone: boneMap.has('weapon_r') ? 'weapon_r' : 'hand_r' },
    { tag: 'tag_weakpoint', bone: boneMap.has('weakpoint') ? 'weakpoint' : 'chest' },
  ];
  const numTags = tagSpecs.length;

  const frameMeta = [];
  const allTagFrames = [];
  const allSurfFrames = []; // each frame: Int16Array(numVerts*4) [x,y,z,norm]

  const tmpPos = new THREE.Vector3();
  const tmpNorm = new THREE.Vector3();
  const skinMat = new THREE.Matrix4();
  const normMat = new THREE.Matrix3();
  const xAxis = new THREE.Vector3(), yAxis = new THREE.Vector3(), zAxis = new THREE.Vector3(), origin = new THREE.Vector3();

  for (let f = 0; f < numFrames; f++) {
    const clip = ANIM_CLIPS.find((c) => f >= c.firstFrame && f < c.firstFrame + c.numFrames);
    const localF = f - clip.firstFrame;
    const u = localF / clip.numFrames;
    setPose(boneMap, clip.name, u, animProfile);
    mesh.updateMatrixWorld(true);
    skeleton.update();

    // Precompute bone skin matrices (bone.matrixWorld * boneInverse)
    const boneMats = skeleton.bones.map((b, i) =>
      new THREE.Matrix4().multiplyMatrices(b.matrixWorld, skeleton.boneInverses[i])
    );
    const boneNormMats = boneMats.map((m) => new THREE.Matrix3().getNormalMatrix(m));

    // Evaluate tags
    const frameTags = [];
    for (const ts of tagSpecs) {
      const bEntry = boneMap.get(ts.bone) || boneMap.get('root');
      const m = bEntry.bone.matrixWorld;
      m.extractBasis(xAxis, yAxis, zAxis);
      origin.setFromMatrixPosition(m);
      const qOrigin = toQ3Pos(origin);
      const qFwd = toQ3Dir(zAxis);
      const qLeft = toQ3Dir(xAxis.clone().negate());
      const qUp = toQ3Dir(yAxis);
      frameTags.push({
        name: ts.tag,
        origin: qOrigin,
        axis: [qFwd.toArray(), qLeft.toArray(), qUp.toArray()],
      });
    }
    allTagFrames.push(frameTags);

    // Evaluate skinned vertices + frame bounds
    let minX = Infinity, minY = Infinity, minZ = Infinity;
    let maxX = -Infinity, maxY = -Infinity, maxZ = -Infinity;
    const vBuf = Buffer.alloc(numVerts * 8);

    for (let v = 0; v < numVerts; v++) {
      const j = skinIdxAttr.getX(v);
      tmpPos.fromBufferAttribute(posAttr, v).applyMatrix4(boneMats[j]);
      tmpNorm.fromBufferAttribute(normAttr, v).applyMatrix3(boneNormMats[j]).normalize();
      const [qx, qy, qz] = toQ3Pos(tmpPos);
      const qn = toQ3Dir(tmpNorm);

      if (qx < minX) minX = qx; if (qx > maxX) maxX = qx;
      if (qy < minY) minY = qy; if (qy > maxY) maxY = qy;
      if (qz < minZ) minZ = qz; if (qz > maxZ) maxZ = qz;

      const ix = Math.max(-32767, Math.min(32767, Math.round(qx * 64)));
      const iy = Math.max(-32767, Math.min(32767, Math.round(qy * 64)));
      const iz = Math.max(-32767, Math.min(32767, Math.round(qz * 64)));
      const encN = encodeMd3Normal(qn.x, qn.y, qn.z);

      vBuf.writeInt16LE(ix, v * 8 + 0);
      vBuf.writeInt16LE(iy, v * 8 + 2);
      vBuf.writeInt16LE(iz, v * 8 + 4);
      vBuf.writeUInt16LE(encN, v * 8 + 6);
    }

    const cx = (minX + maxX) * 0.5, cy = (minY + maxY) * 0.5, cz = (minZ + maxZ) * 0.5;
    const radius = Math.hypot(maxX - cx, maxY - cy, maxZ - cz);
    frameMeta.push({
      min: [minX, minY, minZ],
      max: [maxX, maxY, maxZ],
      origin: [0, 0, 0],
      radius,
      name: `${clip.name}_${String(localF).padStart(2, '0')}`,
    });
    allSurfFrames.push(vBuf);
  }

  // Restore strict T-pose after baking MD3 frames
  resetToTPose(buildResult);

  // Assemble binary IDP3 v15 layout
  const HEADER_SIZE = 108;
  const FRAME_SIZE = 56;
  const TAG_SIZE = 112;
  const SURF_HDR_SIZE = 108;
  const SHADER_SIZE = 68;

  const ofsFrames = HEADER_SIZE;
  const ofsTags = ofsFrames + numFrames * FRAME_SIZE;
  const ofsSurfaces = ofsTags + numFrames * numTags * TAG_SIZE;

  const surfOfsTriangles = SURF_HDR_SIZE;
  const surfOfsShaders = surfOfsTriangles + numTris * 12;
  const surfOfsSt = surfOfsShaders + SHADER_SIZE;
  const surfOfsXyz = surfOfsSt + numVerts * 8;
  const surfSize = surfOfsXyz + numFrames * numVerts * 8;
  const totalSize = ofsSurfaces + surfSize;

  const out = Buffer.alloc(totalSize);

  // MD3 Header (108 bytes)
  out.write('IDP3', 0, 'ascii');
  out.writeInt32LE(15, 4);                  // version 15
  writeFixedStr(out, 8, `${name}.md3`, 64); // name
  out.writeInt32LE(0, 72);                  // flags
  out.writeInt32LE(numFrames, 76);
  out.writeInt32LE(numTags, 80);
  out.writeInt32LE(1, 84);                  // numSurfaces
  out.writeInt32LE(0, 88);                  // numSkins
  out.writeInt32LE(ofsFrames, 92);
  out.writeInt32LE(ofsTags, 96);
  out.writeInt32LE(ofsSurfaces, 100);
  out.writeInt32LE(totalSize, 104);

  // Frames
  for (let f = 0; f < numFrames; f++) {
    const o = ofsFrames + f * FRAME_SIZE;
    const fm = frameMeta[f];
    for (let k = 0; k < 3; k++) out.writeFloatLE(fm.min[k], o + k * 4);
    for (let k = 0; k < 3; k++) out.writeFloatLE(fm.max[k], o + 12 + k * 4);
    for (let k = 0; k < 3; k++) out.writeFloatLE(fm.origin[k], o + 24 + k * 4);
    out.writeFloatLE(fm.radius, o + 36);
    writeFixedStr(out, o + 40, fm.name, 16);
  }

  // Tags
  for (let f = 0; f < numFrames; f++) {
    for (let t = 0; t < numTags; t++) {
      const o = ofsTags + (f * numTags + t) * TAG_SIZE;
      const tg = allTagFrames[f][t];
      writeFixedStr(out, o, tg.name, 64);
      for (let k = 0; k < 3; k++) out.writeFloatLE(tg.origin[k], o + 64 + k * 4);
      for (let r = 0; r < 3; r++) {
        for (let c = 0; c < 3; c++) {
          out.writeFloatLE(tg.axis[r][c], o + 76 + (r * 3 + c) * 4);
        }
      }
    }
  }

  // Surface header (108 bytes)
  const so = ofsSurfaces;
  out.write('IDP3', so, 'ascii');
  writeFixedStr(out, so + 4, `${name}_body`, 64);
  out.writeInt32LE(0, so + 68);             // flags
  out.writeInt32LE(numFrames, so + 72);
  out.writeInt32LE(1, so + 76);             // numShaders
  out.writeInt32LE(numVerts, so + 80);
  out.writeInt32LE(numTris, so + 84);
  out.writeInt32LE(surfOfsTriangles, so + 88);
  out.writeInt32LE(surfOfsShaders, so + 92);
  out.writeInt32LE(surfOfsSt, so + 96);
  out.writeInt32LE(surfOfsXyz, so + 100);
  out.writeInt32LE(surfSize, so + 104);

  // Triangles
  for (let t = 0; t < numTris; t++) {
    const o = so + surfOfsTriangles + t * 12;
    out.writeInt32LE(idxAttr.getX(t * 3 + 0), o + 0);
    out.writeInt32LE(idxAttr.getX(t * 3 + 1), o + 4);
    out.writeInt32LE(idxAttr.getX(t * 3 + 2), o + 8);
  }

  // Shader (68 bytes)
  writeFixedStr(out, so + surfOfsShaders, 'textures/vesper_psx_atlas.png', 64);
  out.writeInt32LE(0, so + surfOfsShaders + 64);

  // ST (UVs)
  for (let v = 0; v < numVerts; v++) {
    const o = so + surfOfsSt + v * 8;
    out.writeFloatLE(uvAttr.getX(v), o + 0);
    out.writeFloatLE(uvAttr.getY(v), o + 4);
  }

  // Per-frame XYZ + Normals
  for (let f = 0; f < numFrames; f++) {
    allSurfFrames[f].copy(out, so + surfOfsXyz + f * numVerts * 8);
  }

  const outDir = dirname(outPath);
  mkdirSync(outDir, { recursive: true });
  writeFileSync(outPath, out);

  // Write/update animations.json clip table alongside MD3s
  const animJsonPath = join(outDir, 'animations.json');
  let animTable = { format: 'IDP3-v15', totalFrames: numFrames, tags: tagSpecs.map((t) => t.tag), clips: ANIM_CLIPS, models: {} };
  if (existsSync(animJsonPath)) {
    try { animTable = JSON.parse(readFileSync(animJsonPath, 'utf8')); } catch {}
  }
  animTable.models = animTable.models || {};
  animTable.models[basename(outPath)] = {
    style: animProfile.style || 'duelist',
    frames: numFrames,
    vertices: numVerts,
    triangles: numTris,
  };
  writeFileSync(animJsonPath, JSON.stringify(animTable, null, 2) + '\n');

  return {
    path: outPath,
    bytes: out.length,
    frames: numFrames,
    tags: tagSpecs.map((t) => t.tag),
    vertices: numVerts,
    triangles: numTris,
  };
}

export async function exportEnemyPair(buildResult, outDir, slug, animProfile = {}) {
  const glbPath = join(outDir, `${slug}.glb`);
  const md3Path = join(outDir, `${slug}.md3`);
  const glb = await exportRiggedGLB(buildResult, glbPath);
  const md3 = exportAnimatedMD3(buildResult, md3Path, animProfile);
  return { slug, glb, md3 };
}
