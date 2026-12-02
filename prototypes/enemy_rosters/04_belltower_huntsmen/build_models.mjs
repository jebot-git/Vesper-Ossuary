#!/usr/bin/env node
// Alternate Enemy Roster 04: The Belltower Huntsmen
// Generates 5 PSX/Saturn faceted T-posed rigged .glb + animated .md3 models.

import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { createHumanoidRig, exportEnemyPair } from '../shared/psx_kit.mjs';

const __dirname = dirname(fileURLToPath(import.meta.url));
const OUT_DIR = join(__dirname, 'models');

// ---------------------------------------------------------------------------
// Shared helper pieces for Belltower Huntsmen silhouettes
// ---------------------------------------------------------------------------

function addEyes(r, headJoint, headPos, s, mat = 'porcelain', tint = [1.0, 1.0, 1.0]) {
  const [hx, hy, hz] = headPos;
  // Recessed dark eye sockets
  r.box(headJoint, 'dark', [hx - 0.032 * s, hy + 0.015 * s, hz + 0.088 * s], [0.036 * s, 0.024 * s, 0.028 * s]);
  r.box(headJoint, 'dark', [hx + 0.032 * s, hy + 0.015 * s, hz + 0.088 * s], [0.036 * s, 0.024 * s, 0.028 * s]);
  // Wet luminescent pupils
  r.box(headJoint, mat, [hx - 0.032 * s, hy + 0.016 * s, hz + 0.102 * s], [0.018 * s, 0.014 * s, 0.012 * s], [0, 0, 0], tint);
  r.box(headJoint, mat, [hx + 0.032 * s, hy + 0.016 * s, hz + 0.102 * s], [0.018 * s, 0.014 * s, 0.012 * s], [0, 0, 0], tint);
}

function addTricornHat(r, headJoint, headPos, s, mat = 'dark', trimMat = 'brass') {
  const [hx, hy, hz] = headPos;
  const brimY = hy + 0.115 * s;
  // Crown
  r.loft(headJoint, mat, [
    [brimY - 0.01 * s, 0.098 * s, 0.108 * s, hx, hz],
    [brimY + 0.08 * s, 0.082 * s, 0.092 * s, hx, hz - 0.005 * s],
    [brimY + 0.115 * s, 0.055 * s, 0.062 * s, hx, hz - 0.01 * s],
  ], 6);
  // Wide upturned tricorn brim (3 dramatic cocked flaps)
  r.box(headJoint, mat, [hx, brimY + 0.015 * s, hz + 0.115 * s], [0.16 * s, 0.022 * s, 0.12 * s], [-0.42, 0, 0]);
  r.box(headJoint, mat, [hx - 0.115 * s, brimY + 0.025 * s, hz - 0.02 * s], [0.14 * s, 0.022 * s, 0.21 * s], [0.08, 0.25, -0.52]);
  r.box(headJoint, mat, [hx + 0.115 * s, brimY + 0.025 * s, hz - 0.02 * s], [0.14 * s, 0.022 * s, 0.21 * s], [0.08, -0.25, 0.52]);
  // Rear brim lip
  r.box(headJoint, mat, [hx, brimY + 0.02 * s, hz - 0.115 * s], [0.19 * s, 0.02 * s, 0.09 * s], [0.35, 0, 0]);
  // Brass hatband & front buckle
  r.prism(headJoint, trimMat, [hx, brimY + 0.022 * s, hz], 0.102 * s, 0.098 * s, 0.022 * s, 6);
  r.box(headJoint, trimMat, [hx, brimY + 0.03 * s, hz + 0.098 * s], [0.034 * s, 0.032 * s, 0.016 * s]);
}

function addTatteredCoatSkirt(r, pelPos, s, mat = 'oxblood', opts = {}) {
  const [px, py, pz] = pelPos;
  const drop = (opts.drop ?? 0.68) * s;
  const spread = (opts.spread ?? 0.28) * s;
  const depth = (opts.depth ?? 0.16) * s;
  // Back coat tail (split into 3 jagged panels)
  r.veil('pelvis', mat, [px, py + 0.02 * s, pz - 0.09 * s], 0.22 * s, spread * 1.15, drop, depth * 0.45);
  r.veil('pelvis', mat, [px - 0.13 * s, py + 0.01 * s, pz - 0.03 * s], 0.14 * s, 0.20 * s, drop * 0.94, depth * 0.55);
  r.veil('pelvis', mat, [px + 0.13 * s, py + 0.01 * s, pz - 0.03 * s], 0.14 * s, 0.20 * s, drop * 0.96, depth * 0.55);
  // Front open coat panels framing legs
  if (opts.openFront !== false) {
    r.veil('pelvis', mat, [px - 0.11 * s, py + 0.02 * s, pz + 0.075 * s], 0.10 * s, 0.14 * s, drop * 0.88, 0.035 * s);
    r.veil('pelvis', mat, [px + 0.11 * s, py + 0.02 * s, pz + 0.075 * s], 0.10 * s, 0.14 * s, drop * 0.86, 0.035 * s);
  }
}

function addShoulderMantle(r, chestPos, neckPos, s, mat = 'oxblood', widthMult = 1.0) {
  const [cx, cy, cz] = chestPos;
  const ny = neckPos[1];
  // Jagged Yharnam hunter capelet across shoulders and upper chest
  r.loft('chest', mat, [
    [cy - 0.04 * s, 0.29 * s * widthMult, 0.19 * s, cx, cz - 0.01 * s],
    [cy + 0.12 * s, 0.25 * s * widthMult, 0.16 * s, cx, cz],
    [ny + 0.02 * s, 0.14 * s, 0.12 * s, cx, neckPos[2]],
  ], 7, false, true);
  // Upturned jagged collar
  r.loft('neck', mat, [
    [ny - 0.01 * s, 0.11 * s, 0.10 * s, neckPos[0], neckPos[2]],
    [ny + 0.09 * s, 0.135 * s, 0.12 * s, neckPos[0], neckPos[2] - 0.015 * s],
  ], 6, false, false);
}

function addBandageWraps(r, joint, p0, p1, r0, r1, count = 3) {
  for (let i = 0; i < count; i++) {
    const t = (i + 0.5) / count;
    const x = p0[0] + (p1[0] - p0[0]) * t;
    const y = p0[1] + (p1[1] - p0[1]) * t;
    const z = p0[2] + (p1[2] - p0[2]) * t;
    const rad = r0 + (r1 - r0) * t + 0.008;
    // Slight angular offset along the limb axis
    const dx = p1[0] - p0[0], dy = p1[1] - p0[1], dz = p1[2] - p0[2];
    const len = Math.hypot(dx, dy, dz) || 1;
    const step = 0.018;
    r.limb(
      joint,
      'linen',
      [x - (dx / len) * step, y - (dy / len) * step, z - (dz / len) * step],
      [x + (dx / len) * step, y + (dy / len) * step, z + (dz / len) * step],
      rad,
      rad * 0.96,
      6,
      [0.92, 0.90, 0.86]
    );
  }
}

// ---------------------------------------------------------------------------
// 1. Crooked-Hood Stalker (skirmisher, ~1.65 m crouched)
// ---------------------------------------------------------------------------
function buildCrookedHoodStalker() {
  const h = 1.65;
  const s = h / 1.85;
  const r = createHumanoidRig({
    name: 'crooked_hood_stalker',
    height: h,
    legLength: 0.78 * s,
    hipWidth: 0.11 * s,
    shoulderWidth: 0.20 * s,
    shoulderY: 1.38 * s,
    upperArmLength: 0.28 * s,
    forearmLength: 0.28 * s,
    handLength: 0.10 * s,
    torsoHunch: 0.075 * s,
    neckY: 1.46 * s,
    headY: 1.56 * s,
    weakpointParent: 'head',
    weakpointOffset: [0, 0.01 * s, 0.11 * s],
  });

  // Bandaged gaunt anatomy
  r.addHumanoidBase({
    coat: 'linen',
    skin: 'hide',
    trim: 'oxblood',
    boot: 'linen',
    bulk: 0.86,
    includeHead: false,
  });

  const pHead = r.pos('head');
  const pNeck = r.pos('neck');
  const pChest = r.pos('chest');
  const pPelvis = r.pos('pelvis');

  // Pale bandaged skull-like face inside hood
  r.loft('head', 'hide', [
    [pHead[1] - 0.08 * s, 0.068 * s, 0.078 * s, pHead[0], pHead[2]],
    [pHead[1] + 0.01 * s, 0.086 * s, 0.098 * s, pHead[0], pHead[2]],
    [pHead[1] + 0.10 * s, 0.078 * s, 0.088 * s, pHead[0], pHead[2]],
  ], 6, true, true, [0.78, 0.82, 0.84]);
  // Damp gauze jaw wrap
  r.box('jaw', 'linen', [pHead[0], pHead[1] - 0.048 * s, pHead[2] + 0.055 * s], [0.115 * s, 0.052 * s, 0.08 * s]);
  // Glowing wet eyes
  addEyes(r, 'head', pHead, s, 'porcelain', [0.85, 1.0, 1.0]);

  // Iconic crooked pointed oxblood hood bent sharply to the side
  r.loft('head', 'oxblood', [
    [pHead[1] - 0.07 * s, 0.125 * s, 0.135 * s, pHead[0], pHead[2] - 0.015 * s],
    [pHead[1] + 0.05 * s, 0.130 * s, 0.140 * s, pHead[0] - 0.01 * s, pHead[2] - 0.025 * s],
    [pHead[1] + 0.17 * s, 0.095 * s, 0.110 * s, pHead[0] - 0.035 * s, pHead[2] - 0.055 * s],
    [pHead[1] + 0.28 * s, 0.042 * s, 0.050 * s, pHead[0] - 0.085 * s, pHead[2] - 0.095 * s],
    [pHead[1] + 0.34 * s, 0.012 * s, 0.015 * s, pHead[0] - 0.145 * s, pHead[2] - 0.125 * s],
  ], 6, false, true);

  // Ragged oxblood shoulder shawl / cowl
  addShoulderMantle(r, pChest, pNeck, s, 'oxblood', 1.05);
  // Tattered oxblood front loincloth & back ribbon tails
  r.veil('pelvis', 'oxblood', [pPelvis[0], pPelvis[1] + 0.04 * s, pPelvis[2] + 0.09 * s], 0.17 * s, 0.24 * s, 0.44 * s, 0.04 * s);
  r.veil('pelvis', 'oxblood', [pPelvis[0], pPelvis[1] + 0.03 * s, pPelvis[2] - 0.09 * s], 0.19 * s, 0.27 * s, 0.46 * s, 0.04 * s);
  // Belt + side pouch
  r.prism('pelvis', 'hide', [pPelvis[0], pPelvis[1] + 0.04 * s, pPelvis[2]], 0.145 * s, 0.14 * s, 0.045 * s, 6);
  r.box('pelvis', 'hide', [pPelvis[0] + 0.15 * s, pPelvis[1] - 0.02 * s, pPelvis[2] + 0.03 * s], [0.06 * s, 0.09 * s, 0.08 * s]);

  // Splinted donor-bone forearms with leather-strapped bracers & dual bone-hook blades
  for (const side of ['l', 'r']) {
    const sign = side === 'l' ? 1 : -1;
    const fa = r.pos(`forearm_${side}`);
    const ha = r.pos(`hand_${side}`);
    const wp = r.pos(`weapon_${side}`);

    // Leather & brass forearm splint bracer
    r.limb(`forearm_${side}`, 'hide', fa, ha, 0.052 * s, 0.044 * s, 6);
    // Bone splint spikes along outer forearm
    for (let k = 0; k < 3; k++) {
      const t = 0.25 + k * 0.25;
      const sx = fa[0] + (ha[0] - fa[0]) * t;
      const sy = fa[1] + 0.04 * s;
      const sz = fa[2];
      r.limb(`forearm_${side}`, 'bone', [sx, sy, sz], [sx - sign * 0.02 * s, sy + 0.05 * s, sz - 0.02 * s], 0.012 * s, 0.004 * s, 4);
    }
    // Brass wrist pins
    r.prism(`hand_${side}`, 'brass', ha, 0.048 * s, 0.048 * s, 0.03 * s, 6, [0, 0, Math.PI / 2]);

    // Curved bone-hook shear blade extending forward & down from each wrist
    const gripStart = [wp[0], wp[1] + 0.04 * s, wp[2] - 0.06 * s];
    const bladeMid = [wp[0] + sign * 0.06 * s, wp[1] - 0.24 * s, wp[2] + 0.14 * s];
    const hookTip = [wp[0] + sign * 0.02 * s, wp[1] - 0.34 * s, wp[2] + 0.02 * s];
    r.limb(`weapon_${side}`, 'iron', gripStart, [wp[0], wp[1] - 0.04 * s, wp[2] + 0.04 * s], 0.018 * s, 0.015 * s, 5);
    r.blade(`weapon_${side}`, 'bone', [wp[0], wp[1] - 0.02 * s, wp[2] + 0.02 * s], bladeMid, 0.075 * s, 0.016 * s, 0.14 * sign);
    r.blade(`weapon_${side}`, 'iron', bladeMid, hookTip, 0.065 * s, 0.014 * s, -0.18 * sign);
    // Rear spur hook
    r.blade(`weapon_${side}`, 'bone', [wp[0], wp[1] - 0.08 * s, wp[2] + 0.04 * s], [wp[0] + sign * 0.09 * s, wp[1] - 0.15 * s, wp[2] + 0.15 * s], 0.032 * s, 0.01 * s);
  }

  // Leg bandage wraps
  for (const side of ['l', 'r']) {
    addBandageWraps(r, `thigh_${side}`, r.pos(`thigh_${side}`), r.pos(`shin_${side}`), 0.074 * s, 0.058 * s, 3);
    addBandageWraps(r, `shin_${side}`, r.pos(`shin_${side}`), r.pos(`foot_${side}`), 0.052 * s, 0.042 * s, 3);
  }

  return r.build();
}

// ---------------------------------------------------------------------------
// 2. Lantern-Barrel Musketeer (ranged, ~1.85 m upright)
// ---------------------------------------------------------------------------
function buildLanternBarrelMusketeer() {
  const h = 1.85;
  const s = h / 1.85;
  const r = createHumanoidRig({
    name: 'lantern_barrel_musketeer',
    height: h,
    legLength: 0.90 * s,
    hipWidth: 0.11 * s,
    shoulderWidth: 0.21 * s,
    shoulderY: 1.47 * s,
    upperArmLength: 0.29 * s,
    forearmLength: 0.28 * s,
    handLength: 0.11 * s,
    torsoHunch: 0.02 * s,
    neckY: 1.55 * s,
    headY: 1.66 * s,
    weakpointParent: 'chest',
    weakpointOffset: [0, 0.02 * s, 0.16 * s],
  });

  r.addHumanoidBase({
    coat: 'oxblood',
    skin: 'hide',
    trim: 'hide',
    boot: 'dark',
    bulk: 0.96,
    includeHead: true,
  });

  const pHead = r.pos('head');
  const pNeck = r.pos('neck');
  const pChest = r.pos('chest');
  const pPelvis = r.pos('pelvis');

  // Bandaged jaw & stern shadowed eyes under wide-brim tricorn hunter hat
  r.box('jaw', 'linen', [pHead[0], pHead[1] - 0.045 * s, pHead[2] + 0.058 * s], [0.125 * s, 0.055 * s, 0.08 * s]);
  addEyes(r, 'head', pHead, s, 'ember', [1.0, 0.85, 0.55]);
  addTricornHat(r, 'head', pHead, s, 'dark', 'brass');

  // Heavy tattered dark-oxblood hunter trench-coat & shoulder mantle
  addShoulderMantle(r, pChest, pNeck, s, 'oxblood', 1.10);
  addTatteredCoatSkirt(r, pPelvis, s, 'oxblood', { drop: 0.72, spread: 0.30 });

  // Double-breasted leather belt & brass buckles
  r.prism('pelvis', 'dark', [pPelvis[0], pPelvis[1] + 0.05 * s, pPelvis[2]], 0.165 * s, 0.16 * s, 0.055 * s, 6);
  r.box('pelvis', 'brass', [pPelvis[0], pPelvis[1] + 0.05 * s, pPelvis[2] + 0.155 * s], [0.055 * s, 0.055 * s, 0.025 * s]);

  // Chest ward-bells & wax-sealed powder vials bandolier
  for (let i = -1; i <= 1; i++) {
    r.bell('chest', 'brass', [pChest[0] + i * 0.075 * s, pChest[1] + 0.02 * s, pChest[2] + 0.155 * s], 0.032 * s, 0.014 * s, 0.055 * s, 6);
  }
  r.phial('chest', 'glass', [pChest[0] - 0.12 * s, pChest[1] - 0.04 * s, pChest[2] + 0.135 * s], 0.022 * s, 0.075 * s, [0.15, 0, 0.2], 'ember');
  r.phial('chest', 'glass', [pChest[0] + 0.12 * s, pChest[1] - 0.04 * s, pChest[2] + 0.135 * s], 0.022 * s, 0.075 * s, [0.15, 0, -0.2], 'teal');

  // Heavy leather gauntlets / cuffs
  for (const side of ['l', 'r']) {
    const ha = r.pos(`hand_${side}`);
    const fa = r.pos(`forearm_${side}`);
    r.limb(`forearm_${side}`, 'dark', [fa[0] * 0.4 + ha[0] * 0.6, ha[1], ha[2]], ha, 0.056 * s, 0.046 * s, 6);
  }

  // Brass Lantern-Blunderbuss attached to right weapon joint (angled diagonally so barrel, stock & muzzle read clearly)
  const wr = r.pos('weapon_r');
  const gunAxis = [-0.42, 0.08, 0.90]; // angled forward-outward for dramatic 3/4 silhouette
  const gunPt = (dist, dy = 0) => [
    wr[0] + gunAxis[0] * dist * s,
    wr[1] + (gunAxis[1] * dist + dy) * s,
    wr[2] + gunAxis[2] * dist * s,
  ];
  // Wooden rifle stock extending rearward
  r.limb('weapon_r', 'wood', gunPt(-0.34, -0.05), gunPt(0.05, 0.0), 0.045 * s, 0.036 * s, 5);
  r.prism('weapon_r', 'brass', gunPt(-0.35, -0.05), 0.048 * s, 0.046 * s, 0.03 * s, 5, [Math.PI / 2, -0.42, 0]);
  // Receiver & flintlock hammer
  r.box('weapon_r', 'iron', gunPt(0.04, 0.015), [0.065 * s, 0.075 * s, 0.16 * s], [0, -0.42, 0]);
  r.box('weapon_r', 'brass', gunPt(0.03, 0.065), [0.025 * s, 0.06 * s, 0.045 * s], [0.35, -0.42, 0]);
  // Long tarnished brass blunderbuss barrel
  r.limb('weapon_r', 'brass', gunPt(0.08, 0.03), gunPt(0.56, 0.03), 0.034 * s, 0.046 * s, 7);
  // Flared blunderbuss muzzle bell + glowing ember muzzle core
  r.limb('weapon_r', 'brass', gunPt(0.54, 0.03), gunPt(0.66, 0.03), 0.046 * s, 0.078 * s, 7);
  r.limb('weapon_r', 'ember', gunPt(0.62, 0.03), gunPt(0.67, 0.03), 0.046 * s, 0.052 * s, 6);
  // Barrel iron binding rings
  r.limb('weapon_r', 'iron', gunPt(0.26, 0.03), gunPt(0.30, 0.03), 0.046 * s, 0.046 * s, 6);
  r.limb('weapon_r', 'iron', gunPt(0.43, 0.03), gunPt(0.47, 0.03), 0.050 * s, 0.050 * s, 6);

  // Swinging brass ember-lantern hung directly beneath the muzzle (iconic silhouette & weakpoint)
  const hangPt = gunPt(0.46, 0.01);
  const lanC = [hangPt[0], hangPt[1] - 0.17 * s, hangPt[2]];
  r.limb('weapon_r', 'iron', hangPt, [lanC[0], lanC[1] + 0.09 * s, lanC[2]], 0.008 * s, 0.008 * s, 4);
  r.prism('weapon_r', 'brass', [lanC[0], lanC[1] + 0.09 * s, lanC[2]], 0.065 * s, 0.025 * s, 0.045 * s, 6);
  r.cage('weapon_r', 'brass', lanC, 0.068 * s, 0.080 * s, 0.068 * s, 4, 0.009 * s);
  r.prism('weapon_r', 'ember', lanC, 0.048 * s, 0.042 * s, 0.12 * s, 6);
  r.prism('weapon_r', 'brass', [lanC[0], lanC[1] - 0.09 * s, lanC[2]], 0.035 * s, 0.065 * s, 0.035 * s, 6);

  // Tall cuffed boots
  for (const side of ['l', 'r']) {
    const kn = r.pos(`shin_${side}`);
    r.prism(`shin_${side}`, 'dark', [kn[0], kn[1] - 0.06 * s, kn[2]], 0.072 * s, 0.082 * s, 0.09 * s, 6);
  }

  return r.build();
}

// ---------------------------------------------------------------------------
// 3. Bone-Cleaver Huntsman (duelist, ~1.95 m broad stance)
// ---------------------------------------------------------------------------
function buildBoneCleaverHuntsman() {
  const h = 1.95;
  const s = h / 1.85;
  const r = createHumanoidRig({
    name: 'bone_cleaver_huntsman',
    height: h,
    legLength: 0.94 * s,
    hipWidth: 0.12 * s,
    shoulderWidth: 0.23 * s,
    shoulderY: 1.48 * s,
    upperArmLength: 0.30 * s,
    forearmLength: 0.36 * s, // Elongated bone-grafted right forearm
    handLength: 0.11 * s,
    torsoHunch: 0.03 * s,
    neckY: 1.56 * s,
    headY: 1.67 * s,
    weakpointParent: 'chest',
    weakpointOffset: [-0.24 * s, 0.02 * s, 0.12 * s],
  });

  r.addHumanoidBase({
    coat: 'oxblood',
    skin: 'linen',
    trim: 'oxblood',
    boot: 'dark',
    bulk: 1.02,
    includeHead: false,
  });

  const pHead = r.pos('head');
  const pNeck = r.pos('neck');
  const pChest = r.pos('chest');
  const pPelvis = r.pos('pelvis');

  // Bandaged hunter face with oxblood lower scarf & glowing wet eyes
  r.loft('head', 'linen', [
    [pHead[1] - 0.08 * s, 0.078 * s, 0.088 * s, pHead[0], pHead[2]],
    [pHead[1] + 0.02 * s, 0.094 * s, 0.106 * s, pHead[0], pHead[2]],
    [pHead[1] + 0.11 * s, 0.086 * s, 0.094 * s, pHead[0], pHead[2]],
  ], 6);
  // Oxblood face mask over nose & jaw
  r.box('jaw', 'oxblood', [pHead[0], pHead[1] - 0.038 * s, pHead[2] + 0.066 * s], [0.13 * s, 0.082 * s, 0.078 * s]);
  addEyes(r, 'head', pHead, s, 'porcelain', [0.85, 1.0, 1.0]);
  addTricornHat(r, 'head', pHead, s, 'dark', 'brass');

  // Tattered oxblood trench-cloak, ruffled linen cravat, shoulder capelet
  addShoulderMantle(r, pChest, pNeck, s, 'oxblood', 1.15);
  r.box('chest', 'linen', [pChest[0], pChest[1] + 0.12 * s, pChest[2] + 0.125 * s], [0.09 * s, 0.14 * s, 0.045 * s]);
  addTatteredCoatSkirt(r, pPelvis, s, 'oxblood', { drop: 0.76, spread: 0.34 });

  // Cross-chest leather baldric & waist belt with 3 dangling brass ward-bells
  r.ribbon('chest', 'dark', [
    [pChest[0] - 0.16 * s, pChest[1] + 0.18 * s, pChest[2] + 0.12 * s],
    [pChest[0] + 0.02 * s, pChest[1] + 0.02 * s, pChest[2] + 0.14 * s],
    [pPelvis[0] + 0.14 * s, pPelvis[1] + 0.04 * s, pPelvis[2] + 0.12 * s],
  ], 0.055 * s, 0.018 * s);
  r.prism('pelvis', 'dark', [pPelvis[0], pPelvis[1] + 0.04 * s, pPelvis[2]], 0.175 * s, 0.17 * s, 0.055 * s, 6);
  r.box('pelvis', 'brass', [pPelvis[0], pPelvis[1] + 0.04 * s, pPelvis[2] + 0.165 * s], [0.055 * s, 0.055 * s, 0.025 * s]);
  for (let i = 0; i < 3; i++) {
    r.bell('pelvis', 'brass', [pPelvis[0] + (0.09 + i * 0.055) * s, pPelvis[1] - 0.09 * s, pPelvis[2] + 0.12 * s], 0.032 * s, 0.014 * s, 0.055 * s, 6);
  }

  // Elongated pale bone-grafted RIGHT forearm fused to brass ratchet hinge & giant saw-cleaver
  const faR = r.pos('forearm_r');
  const haR = r.pos('hand_r');
  const wpR = r.pos('weapon_r');
  // Exposed chalky ulna/radius graft & jagged elbow bone spur
  r.limb('forearm_r', 'bone', faR, haR, 0.062 * s, 0.050 * s, 6);
  r.horn('forearm_r', 'bone', [faR[0] + 0.02 * s, faR[1] + 0.03 * s, faR[2] - 0.02 * s], [0.2, 0.9, -0.3], 0.13 * s, 0.024 * s, 0.3, 3, 5);
  r.limb('hand_r', 'bone', haR, wpR, 0.046 * s, 0.036 * s, 5);
  addBandageWraps(r, 'forearm_r', faR, haR, 0.064 * s, 0.054 * s, 2);

  // Brass ratchet-hinge bolt & ember-glinting weakpoint lock at wrist
  r.prism('hand_r', 'brass', [haR[0] - 0.02 * s, haR[1], haR[2] + 0.03 * s], 0.065 * s, 0.065 * s, 0.045 * s, 7, [Math.PI / 2, 0, 0]);
  r.prism('hand_r', 'ember', [haR[0] - 0.02 * s, haR[1], haR[2] + 0.052 * s], 0.026 * s, 0.026 * s, 0.015 * s, 6, [Math.PI / 2, 0, 0]);

  // Iconic hinged brass & iron Saw-Cleaver extending down (-Y) with broadside turned toward +Z so profile & teeth read clearly!
  const cleaverBase = [wpR[0], wpR[1] + 0.08 * s, wpR[2] + 0.02 * s];
  const cleaverTip = [wpR[0] + 0.08 * s, wpR[1] - 0.82 * s, wpR[2] + 0.12 * s];
  // Wrapped pommel & brass hand-guard arc
  r.limb('weapon_r', 'wood', [wpR[0] - 0.02 * s, wpR[1] + 0.22 * s, wpR[2] - 0.02 * s], cleaverBase, 0.024 * s, 0.022 * s, 5);
  r.prism('weapon_r', 'brass', [wpR[0] - 0.02 * s, wpR[1] + 0.23 * s, wpR[2] - 0.02 * s], 0.034 * s, 0.028 * s, 0.03 * s, 6);
  r.horn('weapon_r', 'brass', [wpR[0] - 0.03 * s, wpR[1] + 0.14 * s, wpR[2] + 0.01 * s], [0.7, -0.7, 0.1], 0.26 * s, 0.016 * s, 0.85, 4, 4);
  // Heavy brass spine & broad faceted iron cleaver plate facing front
  r.limb('weapon_r', 'brass', [cleaverBase[0] - 0.04 * s, cleaverBase[1], cleaverBase[2]], [cleaverTip[0] - 0.04 * s, cleaverTip[1], cleaverTip[2]], 0.026 * s, 0.020 * s, 5);
  r.box('weapon_r', 'iron', [wpR[0] + 0.05 * s, wpR[1] - 0.42 * s, wpR[2] + 0.07 * s], [0.155 * s, 0.72 * s, 0.024 * s], [0.10, 0.18, 0.10]);
  // Chiseled cleaver tip hook
  r.box('weapon_r', 'iron', [wpR[0] + 0.09 * s, wpR[1] - 0.80 * s, wpR[2] + 0.11 * s], [0.185 * s, 0.11 * s, 0.022 * s], [0.10, 0.18, -0.25]);
  // Bloodied serrated saw-teeth along inner (+X) cutting edge
  for (let t = 0; t < 6; t++) {
    const f = 0.20 + t * 0.125;
    const tx = cleaverBase[0] + (cleaverTip[0] - cleaverBase[0]) * f + 0.09 * s;
    const ty = cleaverBase[1] + (cleaverTip[1] - cleaverBase[1]) * f;
    const tz = cleaverBase[2] + (cleaverTip[2] - cleaverBase[2]) * f;
    r.box('weapon_r', 'tissue', [tx + 0.025 * s, ty, tz], [0.055 * s, 0.036 * s, 0.018 * s], [0, 0.18, 0.45]);
  }

  // Left arm armored hunter glove
  const faL = r.pos('forearm_l');
  const haL = r.pos('hand_l');
  r.limb('forearm_l', 'dark', [faL[0] * 0.45 + haL[0] * 0.55, haL[1], haL[2]], haL, 0.056 * s, 0.046 * s, 6);

  return r.build();
}

// ---------------------------------------------------------------------------
// 4. Clapper-Arm Bellringer (brute, ~2.12 m hulking hunched frame)
// ---------------------------------------------------------------------------
function buildClapperArmBellringer() {
  const h = 2.12;
  const s = h / 1.85;
  const r = createHumanoidRig({
    name: 'clapper_arm_bellringer',
    height: h,
    legLength: 0.90 * s,
    hipWidth: 0.145 * s,
    shoulderWidth: 0.25 * s,
    shoulderY: 1.48 * s,
    upperArmLength: 0.25 * s,
    forearmLength: 0.26 * s,
    handLength: 0.10 * s,
    torsoHunch: 0.095 * s,
    neckY: 1.54 * s,
    headY: 1.63 * s,
    weakpointParent: 'chest',
    weakpointOffset: [-0.20 * s, 0.28 * s, 0.04 * s],
  });

  // Hulking bandaged brute anatomy
  r.addHumanoidBase({
    coat: 'linen',
    skin: 'hide',
    trim: 'iron',
    boot: 'linen',
    bulk: 1.32,
    includeHead: false,
  });

  const pHead = r.pos('head');
  const pChest = r.pos('chest');
  const pPelvis = r.pos('pelvis');
  const pShR = r.pos('shoulder_r');
  const pShL = r.pos('shoulder_l');

  // Heavy bandaged brow & weathered grim head
  r.loft('head', 'hide', [
    [pHead[1] - 0.09 * s, 0.095 * s, 0.105 * s, pHead[0], pHead[2]],
    [pHead[1] + 0.02 * s, 0.115 * s, 0.125 * s, pHead[0], pHead[2]],
    [pHead[1] + 0.12 * s, 0.102 * s, 0.112 * s, pHead[0], pHead[2]],
  ], 6, true, true, [0.76, 0.80, 0.78]);
  // Thick soaked gauze wrapped across crown & forehead
  r.prism('head', 'linen', [pHead[0], pHead[1] + 0.075 * s, pHead[2]], 0.118 * s, 0.110 * s, 0.11 * s, 7);
  addEyes(r, 'head', pHead, s, 'ember', [0.95, 0.80, 0.45]);

  // Tattered desaturated teal/oxblood cassock rags & verdigris chains cinching chest
  r.veil('pelvis', 'teal', [pPelvis[0], pPelvis[1] + 0.05 * s, pPelvis[2] + 0.12 * s], 0.28 * s, 0.34 * s, 0.56 * s, 0.05 * s, [0.75, 0.82, 0.78]);
  r.veil('pelvis', 'oxblood', [pPelvis[0], pPelvis[1] + 0.04 * s, pPelvis[2] - 0.12 * s], 0.30 * s, 0.38 * s, 0.62 * s, 0.06 * s);
  r.ribbon('chest', 'teal', [
    [pShL[0] + 0.04 * s, pShL[1] + 0.04 * s, pShL[2] + 0.05 * s],
    [pChest[0], pChest[1] + 0.02 * s, pChest[2] + 0.19 * s],
    [pPelvis[0] - 0.18 * s, pPelvis[1] + 0.05 * s, pPelvis[2] + 0.13 * s],
  ], 0.11 * s, 0.025 * s, [0.78, 0.84, 0.80]);
  // Heavy iron anchor chains across torso
  r.ribbon('chest', 'iron', [
    [pShR[0] - 0.06 * s, pShR[1] + 0.08 * s, pShR[2] + 0.10 * s],
    [pChest[0] + 0.03 * s, pChest[1] - 0.04 * s, pChest[2] + 0.21 * s],
    [pPelvis[0] + 0.18 * s, pPelvis[1] + 0.02 * s, pPelvis[2] + 0.14 * s],
  ], 0.042 * s, 0.028 * s);

  // Massive tarnished brass shoulder bell-yoke & ward-bell bolted to RIGHT shoulder (iconic brute silhouette)
  const yokeBase = [pShR[0] - 0.05 * s, pShR[1] + 0.08 * s, pShR[2] - 0.02 * s];
  // Timber & iron headstock beam
  r.box('shoulder_r', 'wood', [yokeBase[0], yokeBase[1] + 0.14 * s, yokeBase[2]], [0.34 * s, 0.10 * s, 0.18 * s], [0, 0, -0.35]);
  r.box('shoulder_r', 'iron', [yokeBase[0] - 0.10 * s, yokeBase[1] + 0.11 * s, yokeBase[2]], [0.045 * s, 0.16 * s, 0.20 * s], [0, 0, -0.35]);
  r.box('shoulder_r', 'iron', [yokeBase[0] + 0.10 * s, yokeBase[1] + 0.17 * s, yokeBase[2]], [0.045 * s, 0.16 * s, 0.20 * s], [0, 0, -0.35]);
  // Massive bolted brass shoulder bell dome + glowing cracked crown weakpoint
  r.bell('shoulder_r', 'brass', [yokeBase[0] - 0.02 * s, yokeBase[1] + 0.04 * s, yokeBase[2]], 0.19 * s, 0.095 * s, 0.26 * s, 7);
  r.prism('shoulder_r', 'ember', [yokeBase[0] - 0.02 * s, yokeBase[1] + 0.29 * s, yokeBase[2] + 0.04 * s], 0.052 * s, 0.032 * s, 0.045 * s, 6);
  // Clavicle bone strut bracing the yoke
  r.limb('chest', 'bone', [pChest[0] - 0.04 * s, pChest[1] + 0.04 * s, pChest[2] + 0.14 * s], [yokeBase[0] - 0.02 * s, yokeBase[1] + 0.06 * s, yokeBase[2] + 0.08 * s], 0.026 * s, 0.022 * s, 5);

  // Secondary smaller ward-bell on left shoulder
  r.bell('shoulder_l', 'brass', [pShL[0] + 0.05 * s, pShL[1] + 0.03 * s, pShL[2]], 0.085 * s, 0.035 * s, 0.13 * s, 6);

  // RIGHT ARM: Heavy tarnished brass great-bell & iron clapper fused directly onto forearm/hand!
  const faR = r.pos('forearm_r');
  const haR = r.pos('hand_r');
  const wpR = r.pos('weapon_r');
  addBandageWraps(r, 'upper_arm_r', r.pos('upper_arm_r'), faR, 0.095 * s, 0.085 * s, 3);
  addBandageWraps(r, 'forearm_r', faR, haR, 0.085 * s, 0.075 * s, 3);
  // Heavy iron graft collar at wrist
  r.prism('hand_r', 'iron', haR, 0.09 * s, 0.08 * s, 0.09 * s, 7, [0, 0, Math.PI / 2]);
  // Giant hanging tarnished brass bell-mace + heavy iron clapper suspended from right weapon joint
  r.bell('weapon_r', 'brass', [wpR[0], wpR[1] - 0.34 * s, wpR[2]], 0.22 * s, 0.085 * s, 0.34 * s, 8);
  // Heavy bulbous iron clapper ball protruding below bell rim
  r.limb('weapon_r', 'iron', [wpR[0], wpR[1] - 0.14 * s, wpR[2]], [wpR[0], wpR[1] - 0.44 * s, wpR[2]], 0.026 * s, 0.036 * s, 6);
  r.prism('weapon_r', 'iron', [wpR[0], wpR[1] - 0.46 * s, wpR[2]], 0.062 * s, 0.055 * s, 0.095 * s, 7);

  // Bandaged heavy legs & left forearm
  addBandageWraps(r, 'forearm_l', r.pos('forearm_l'), r.pos('hand_l'), 0.074 * s, 0.060 * s, 3);
  for (const side of ['l', 'r']) {
    addBandageWraps(r, `shin_${side}`, r.pos(`shin_${side}`), r.pos(`foot_${side}`), 0.082 * s, 0.064 * s, 3);
  }

  return r.build();
}

// ---------------------------------------------------------------------------
// 5. The First Plague-Warden (boss, ~2.25 m tall gaunt skeletal hunter)
// ---------------------------------------------------------------------------
function buildFirstPlagueWarden() {
  const h = 2.25;
  const s = h / 1.85;
  const r = createHumanoidRig({
    name: 'first_plague_warden',
    height: h,
    legLength: 1.08 * s,
    hipWidth: 0.115 * s,
    shoulderWidth: 0.21 * s,
    shoulderY: 1.54 * s,
    upperArmLength: 0.27 * s,
    forearmLength: 0.26 * s,
    handLength: 0.10 * s,
    torsoHunch: 0.045 * s,
    neckY: 1.61 * s,
    headY: 1.71 * s,
    weakpointParent: 'chest',
    weakpointOffset: [0, -0.02 * s, 0.12 * s],
  });

  const pPelvis = r.pos('pelvis');
  const pSpine = r.pos('spine');
  const pChest = r.pos('chest');
  const pNeck = r.pos('neck');
  const pHead = r.pos('head');

  // Custom gaunt skeletal torso (dark hollow cavity behind splayed ribs instead of solid coat chest)
  r.loft('pelvis', 'dark', [
    [pPelvis[1] - 0.09 * s, 0.14 * s, 0.10 * s, 0, 0],
    [pPelvis[1] + 0.09 * s, 0.13 * s, 0.095 * s, 0, 0],
  ], 6);
  // Exposed skeletal spine column in back of chest cavity + dark coat lining connecting down to pelvis
  r.limb('spine', 'bone', [0, pPelvis[1] + 0.04 * s, pSpine[2] - 0.03 * s], [0, pNeck[1], pNeck[2] - 0.04 * s], 0.036 * s, 0.032 * s, 6);
  r.box('spine', 'oxblood', [0, pSpine[1] + 0.02 * s, pSpine[2] - 0.095 * s], [0.30 * s, 0.34 * s, 0.05 * s]);
  // Dark shadowed back coat panel behind ribs
  r.box('chest', 'oxblood', [0, pChest[1] + 0.04 * s, pChest[2] - 0.105 * s], [0.36 * s, 0.44 * s, 0.05 * s]);

  // Splayed pale bone ribcage framing the open chest cavity
  for (let i = 0; i < 5; i++) {
    const ry = pChest[1] - 0.10 * s + i * 0.062 * s;
    const radX = (0.145 + Math.sin((i / 4) * Math.PI) * 0.045) * s;
    for (const sign of [-1, 1]) {
      const back = [sign * 0.03 * s, ry, pChest[2] - 0.06 * s];
      const mid = [sign * radX, ry + 0.01 * s, pChest[2] + 0.03 * s];
      const front = [sign * 0.055 * s, ry - 0.01 * s, pChest[2] + 0.125 * s];
      r.limb('chest', 'bone', back, mid, 0.013 * s, 0.012 * s, 5);
      r.limb('chest', 'bone', mid, front, 0.012 * s, 0.010 * s, 5);
    }
  }
  // Clavicles
  for (const sign of [-1, 1]) {
    r.limb('chest', 'bone', [0, pNeck[1] - 0.03 * s, pChest[2] + 0.06 * s], [sign * 0.19 * s, pNeck[1] - 0.05 * s, pChest[2] + 0.02 * s], 0.016 * s, 0.014 * s, 5);
  }

  // ICONIC WEAKPOINT: Cracked tarnished brass greatbell embedded inside open chest cavity with glowing ember core!
  const bellBase = [0, pChest[1] - 0.15 * s, pChest[2] + 0.095 * s];
  // Glowing ember furnace backing inside ribcage
  r.prism('chest', 'ember', [0, pChest[1] + 0.01 * s, pChest[2] + 0.035 * s], 0.105 * s, 0.085 * s, 0.22 * s, 6);
  // Cracked brass greatbell protruding from chest
  r.bell('chest', 'brass', bellBase, 0.145 * s, 0.055 * s, 0.24 * s, 8);
  // Glowing ember crack & molten interior glow beneath bell rim
  r.prism('chest', 'ember', [bellBase[0], bellBase[1] + 0.04 * s, bellBase[2] + 0.02 * s], 0.095 * s, 0.045 * s, 0.10 * s, 6);
  r.box('chest', 'ember', [bellBase[0] + 0.02 * s, bellBase[1] + 0.11 * s, bellBase[2] + 0.105 * s], [0.024 * s, 0.12 * s, 0.025 * s], [0, 0, 0.25]);

  // Gaunt skeletal skull with hollow sockets & glowing wet eyes
  r.limb('neck', 'bone', [0, pNeck[1] - 0.03 * s, pNeck[2] - 0.01 * s], [0, pHead[1] - 0.04 * s, pHead[2]], 0.034 * s, 0.030 * s, 5);
  r.loft('head', 'bone', [
    [pHead[1] - 0.05 * s, 0.065 * s, 0.080 * s, pHead[0], pHead[2]],
    [pHead[1] + 0.03 * s, 0.086 * s, 0.102 * s, pHead[0], pHead[2]],
    [pHead[1] + 0.11 * s, 0.080 * s, 0.092 * s, pHead[0], pHead[2]],
    [pHead[1] + 0.14 * s, 0.045 * s, 0.052 * s, pHead[0], pHead[2]],
  ], 6);
  // Skeletal mandible / jaw
  r.box('jaw', 'bone', [pHead[0], pHead[1] - 0.072 * s, pHead[2] + 0.048 * s], [0.082 * s, 0.045 * s, 0.072 * s]);
  addEyes(r, 'head', pHead, s, 'porcelain', [0.90, 1.0, 1.0]);

  // Battered Victorian hunter top hat + crooked tattered oxblood hood/mantle draped behind skull
  const hatY = pHead[1] + 0.125 * s;
  // Wide battered brim
  r.prism('head', 'dark', [pHead[0], hatY, pHead[2]], 0.155 * s, 0.152 * s, 0.018 * s, 8, [0.08, 0, -0.06]);
  // Tall tapered stovepipe crown
  r.loft('head', 'dark', [
    [hatY, 0.088 * s, 0.096 * s, pHead[0], pHead[2]],
    [hatY + 0.11 * s, 0.082 * s, 0.088 * s, pHead[0] - 0.01 * s, pHead[2] - 0.01 * s],
    [hatY + 0.21 * s, 0.098 * s, 0.104 * s, pHead[0] - 0.02 * s, pHead[2] - 0.02 * s],
  ], 7);
  // Oxblood hatband
  r.prism('head', 'oxblood', [pHead[0], hatY + 0.028 * s, pHead[2]], 0.092 * s, 0.090 * s, 0.032 * s, 7);
  // Crooked trailing oxblood hood/cowl behind the collar & shoulders
  r.loft('neck', 'oxblood', [
    [pNeck[1] - 0.02 * s, 0.13 * s, 0.12 * s, 0, pNeck[2] - 0.02 * s],
    [pHead[1] + 0.06 * s, 0.12 * s, 0.11 * s, -0.03 * s, pHead[2] - 0.08 * s],
    [pHead[1] + 0.18 * s, 0.055 * s, 0.06 * s, -0.09 * s, pHead[2] - 0.14 * s],
  ], 6, false, true);

  // High jagged oxblood hunter lapels, open shoulder mantle (leaving splayed ribs & rib-bell unobstructed!) & floor-sweeping trench-coat
  // Back & shoulder capelet only (does not cover front ribcage)
  r.box('chest', 'oxblood', [0, pChest[1] + 0.17 * s, pChest[2] - 0.08 * s], [0.46 * s, 0.14 * s, 0.10 * s]);
  r.loft('neck', 'oxblood', [
    [pNeck[1] - 0.01 * s, 0.12 * s, 0.11 * s, pNeck[0], pNeck[2]],
    [pNeck[1] + 0.10 * s, 0.15 * s, 0.13 * s, pNeck[0], pNeck[2] - 0.02 * s],
  ], 6, false, false);
  // Open coat front lapels framing the glowing rib-bell down to waist
  for (const sign of [-1, 1]) {
    r.box('chest', 'oxblood', [sign * 0.185 * s, pChest[1] - 0.04 * s, pChest[2] + 0.045 * s], [0.095 * s, 0.48 * s, 0.11 * s], [0, sign * 0.28, 0]);
    r.box('spine', 'oxblood', [sign * 0.155 * s, pSpine[1], pSpine[2] + 0.03 * s], [0.085 * s, 0.24 * s, 0.10 * s], [0, sign * 0.22, 0]);
  }
  addTatteredCoatSkirt(r, pPelvis, s, 'oxblood', { drop: 0.92, spread: 0.36 });
  // Waist belt
  r.prism('pelvis', 'dark', [0, pPelvis[1] + 0.04 * s, 0], 0.155 * s, 0.15 * s, 0.05 * s, 6);
  r.box('pelvis', 'brass', [0, pPelvis[1] + 0.04 * s, 0.145 * s], [0.055 * s, 0.05 * s, 0.025 * s]);

  // Gaunt elongated arms (oxblood sleeves + linen forearm bandages + skeletal hands)
  for (const side of ['l', 'r']) {
    const sh = r.pos(`shoulder_${side}`);
    const ua = r.pos(`upper_arm_${side}`);
    const fa = r.pos(`forearm_${side}`);
    const ha = r.pos(`hand_${side}`);
    const wp = r.pos(`weapon_${side}`);
    r.limb(`shoulder_${side}`, 'oxblood', sh, ua, 0.068 * s, 0.060 * s, 6);
    r.limb(`upper_arm_${side}`, 'oxblood', ua, fa, 0.052 * s, 0.042 * s, 6);
    r.limb(`forearm_${side}`, 'bone', fa, ha, 0.036 * s, 0.028 * s, 5);
    addBandageWraps(r, `forearm_${side}`, fa, ha, 0.042 * s, 0.034 * s, 3);
    r.limb(`hand_${side}`, 'bone', ha, wp, 0.032 * s, 0.022 * s, 5);
  }

  // Gaunt elongated legs (dark trousers + ragged linen shin wraps + bare skeletal feet)
  for (const side of ['l', 'r']) {
    const th = r.pos(`thigh_${side}`);
    const kn = r.pos(`shin_${side}`);
    const ft = r.pos(`foot_${side}`);
    r.limb(`thigh_${side}`, 'dark', th, kn, 0.072 * s, 0.052 * s, 6);
    r.limb(`shin_${side}`, 'bone', kn, ft, 0.042 * s, 0.034 * s, 5);
    addBandageWraps(r, `shin_${side}`, kn, ft, 0.050 * s, 0.040 * s, 4);
    r.box(`foot_${side}`, 'bone', [ft[0], ft[1] * 0.5, ft[2] + 0.045 * s], [0.082 * s, 0.058 * s, 0.21 * s]);
  }

  // Towering hooked tarnished brass shepherd-bell staff held in right hand (`weapon_r`)
  // Positioned vertically along Y so it reads dramatically without crowding neighbors
  const wr = r.pos('weapon_r');
  const staffBot = [wr[0], 0.04, wr[2] + 0.04 * s];
  const staffTop = [wr[0], wr[1] + 0.42 * s, wr[2] + 0.04 * s];
  r.limb('weapon_r', 'brass', staffBot, staffTop, 0.020 * s, 0.024 * s, 6);
  // Decorative collars on staff
  r.prism('weapon_r', 'brass', [wr[0], wr[1] + 0.30 * s, wr[2] + 0.04 * s], 0.042 * s, 0.034 * s, 0.06 * s, 6);
  r.prism('weapon_r', 'iron', [wr[0], wr[1] - 0.04 * s, wr[2] + 0.04 * s], 0.034 * s, 0.034 * s, 0.05 * s, 6);
  // Large shepherd-crook brass hook curving at top of staff
  const hookPts = [
    [wr[0], staffTop[1], staffTop[2]],
    [wr[0] - 0.04 * s, staffTop[1] + 0.14 * s, staffTop[2] + 0.03 * s],
    [wr[0] - 0.14 * s, staffTop[1] + 0.22 * s, staffTop[2] + 0.05 * s],
    [wr[0] - 0.24 * s, staffTop[1] + 0.16 * s, staffTop[2] + 0.04 * s],
    [wr[0] - 0.23 * s, staffTop[1] + 0.04 * s, staffTop[2] + 0.03 * s],
  ];
  for (let i = 0; i < hookPts.length - 1; i++) {
    r.limb('weapon_r', 'brass', hookPts[i], hookPts[i + 1], 0.024 * s, 0.020 * s, 6);
  }
  // Sharp bottom butt-hook
  r.horn('weapon_r', 'brass', staffBot, [0, -0.3, 1], 0.12 * s, 0.018 * s, 0.7, 3, 5);
  // Two small wax-dripping ward-bells hanging from the shepherd's hook!
  r.bell('weapon_r', 'brass', [wr[0] - 0.18 * s, staffTop[1] - 0.08 * s, staffTop[2] + 0.04 * s], 0.052 * s, 0.022 * s, 0.085 * s, 6);
  r.bell('weapon_r', 'brass', [wr[0] - 0.11 * s, staffTop[1] - 0.16 * s, staffTop[2] + 0.04 * s], 0.046 * s, 0.020 * s, 0.078 * s, 6);
  // Wax drips on bells
  r.limb('weapon_r', 'wax', [wr[0] - 0.18 * s, staffTop[1] - 0.08 * s, staffTop[2] + 0.07 * s], [wr[0] - 0.18 * s, staffTop[1] - 0.15 * s, staffTop[2] + 0.07 * s], 0.010 * s, 0.004 * s, 4);

  return r.build();
}

// ---------------------------------------------------------------------------
// Build & export all 5 Belltower Huntsmen
// ---------------------------------------------------------------------------
async function main() {
  const roster = [
    { slug: 'crooked_hood_stalker', build: buildCrookedHoodStalker, anim: { style: 'skirmisher', hunch: 0.22 } },
    { slug: 'lantern_barrel_musketeer', build: buildLanternBarrelMusketeer, anim: { style: 'ranged', hunch: 0.05 } },
    { slug: 'bone_cleaver_huntsman', build: buildBoneCleaverHuntsman, anim: { style: 'duelist', hunch: 0.08 } },
    { slug: 'clapper_arm_bellringer', build: buildClapperArmBellringer, anim: { style: 'brute', hunch: 0.20 } },
    { slug: 'first_plague_warden', build: buildFirstPlagueWarden, anim: { style: 'boss', hunch: 0.10 } },
  ];

  for (const entry of roster) {
    const built = entry.build();
    const res = await exportEnemyPair(built, OUT_DIR, entry.slug, entry.anim);
    console.log(
      `[04_belltower_huntsmen] ${entry.slug}: ${built.triangles} tris, ` +
      `bounds=[${built.bounds.size.map((n) => n.toFixed(2)).join(', ')}]m -> ${res.glbPath}`
    );
  }
}

main().catch((err) => {
  console.error(err);
  process.exit(1);
});
