#!/usr/bin/env node
// Procedural PSX / Sega Saturn 3D models for Roster 02: The Reliquary Penitents.
// Generates T-posed rigged .glb + 60-frame animated .md3 pairs + animations.json.

import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { createHumanoidRig, exportEnemyPair } from '../shared/psx_kit.mjs';

const __dirname = dirname(fileURLToPath(import.meta.url));
const OUT_DIR = join(__dirname, 'models');

function addOffset(p, dx, dy, dz) {
  return [p[0] + dx, p[1] + dy, p[2] + dz];
}

// Helper: draped chain polyline using faceted iron links
function addChain(r, joint, points, linkR = 0.009) {
  for (let i = 0; i < points.length - 1; i++) {
    r.limb(joint, 'iron', points[i], points[i + 1], linkR, linkR, 4);
  }
}

// Helper: small wax candle with glowing ember flame
function addCandle(r, joint, base, height = 0.085, radius = 0.014) {
  const [x, y, z] = base;
  r.prism(joint, 'wax', [x, y + height * 0.5, z], radius, radius * 0.88, height, 5);
  r.prism(joint, 'ember', [x, y + height + 0.018, z], radius * 0.72, 0.002, 0.038, 4);
}

// ---------------------------------------------------------------------------
// 1. Bell-Helm Flagellant (skirmisher, ~1.78 m)
//    Cracked brass bell-helm with dripping wax & candles, bone-grafted
//    forearms, frayed oxblood vestments, chained bone scourge.
// ---------------------------------------------------------------------------
function buildBellHelmFlagellant() {
  const h = 1.78;
  const s = h / 1.85;
  const r = createHumanoidRig({
    name: 'bell_helm_flagellant',
    height: h,
    torsoHunch: 0.045 * s,
    shoulderWidth: 0.205 * s,
    weakpointParent: 'neck',
    weakpointOffset: [0, 0.015 * s, 0.085 * s],
  });

  // Base gaunt anatomy without default head (bell-helm replaces it)
  r.addHumanoidBase({
    coat: 'oxblood',
    skin: 'hide',
    trim: 'oxblood',
    boot: 'hide',
    bulk: 0.88,
    includeHead: false,
  });

  const pPelvis = r.pos('pelvis');
  const pChest = r.pos('chest');
  const pNeck = r.pos('neck');
  const pHead = r.pos('head');

  // Shadowed lower face & wax-blindfolded jaw beneath the bell rim
  r.loft('head', 'hide', [
    [pHead[1] - 0.10 * s, 0.062 * s, 0.070 * s, pHead[0], pHead[2] + 0.01 * s],
    [pHead[1] - 0.02 * s, 0.075 * s, 0.084 * s, pHead[0], pHead[2] + 0.01 * s],
  ], 6);
  // Blood-stained blindfold wrap peeking below bell
  r.loft('head', 'oxblood', [
    [pHead[1] - 0.035 * s, 0.080 * s, 0.088 * s, pHead[0], pHead[2] + 0.01 * s],
    [pHead[1] + 0.025 * s, 0.084 * s, 0.092 * s, pHead[0], pHead[2] + 0.01 * s],
  ], 6);
  // Oxblood neck wrap & exposed wax-streaked throat weakpoint
  r.loft('neck', 'oxblood', [
    [pNeck[1] - 0.03 * s, 0.095 * s, 0.090 * s, pNeck[0], pNeck[2]],
    [pNeck[1] + 0.05 * s, 0.078 * s, 0.078 * s, pNeck[0], pNeck[2] + 0.005 * s],
  ], 6);
  r.prism('weakpoint', 'wax', r.pos('weakpoint'), 0.036 * s, 0.028 * s, 0.055 * s, 5, [0.2, 0, 0]);

  // Iconic oversized cracked brass sanctuary bell-helm
  const bellBaseY = pHead[1] - 0.015 * s;
  r.loft('head', 'brass', [
    [bellBaseY, 0.175 * s, 0.175 * s, pHead[0], pHead[2] - 0.005 * s],
    [bellBaseY + 0.055 * s, 0.138 * s, 0.138 * s, pHead[0], pHead[2] - 0.005 * s],
    [bellBaseY + 0.165 * s, 0.118 * s, 0.118 * s, pHead[0], pHead[2] - 0.005 * s],
    [bellBaseY + 0.255 * s, 0.096 * s, 0.096 * s, pHead[0], pHead[2] - 0.005 * s],
    [bellBaseY + 0.295 * s, 0.052 * s, 0.052 * s, pHead[0], pHead[2] - 0.005 * s],
  ], 8, false, true);
  // Bell rim reinforcement & crown yoke handle
  r.prism('head', 'brass', [pHead[0], bellBaseY + 0.015 * s, pHead[2] - 0.005 * s], 0.180 * s, 0.166 * s, 0.028 * s, 8);
  r.box('head', 'brass', [pHead[0], bellBaseY + 0.32 * s, pHead[2] - 0.005 * s], [0.095 * s, 0.048 * s, 0.042 * s]);
  // Dark vertical crack / chime-slit on the front of the bell
  r.box('head', 'dark', [pHead[0] + 0.015 * s, bellBaseY + 0.09 * s, pHead[2] + 0.138 * s], [0.020 * s, 0.16 * s, 0.025 * s], [0.12, 0, -0.08]);
  // Weeping melted tallow wax drips & candles on bell crown
  for (const [dx, dz, len] of [[-0.08, 0.09, 0.17], [0.06, 0.10, 0.14], [-0.11, -0.02, 0.13], [0.10, 0.01, 0.15]]) {
    r.limb('head', 'wax',
      [pHead[0] + dx * s, bellBaseY + 0.25 * s, pHead[2] + dz * s],
      [pHead[0] + dx * 1.25 * s, bellBaseY + (0.25 - len) * s, pHead[2] + dz * 1.25 * s],
      0.018 * s, 0.008 * s, 4);
  }
  addCandle(r, 'head', [pHead[0] - 0.04 * s, bellBaseY + 0.29 * s, pHead[2] + 0.02 * s], 0.075 * s, 0.013 * s);

  // Tarnished brass shoulder gorget / mantle + dripping shoulder candles
  r.loft('chest', 'brass', [
    [pChest[1] + 0.06 * s, 0.23 * s, 0.14 * s, 0, pChest[2] + 0.01 * s],
    [pChest[1] + 0.17 * s, 0.25 * s, 0.15 * s, 0, pChest[2]],
    [pNeck[1] + 0.01 * s, 0.11 * s, 0.10 * s, 0, pNeck[2]],
  ], 6);
  // Exposed gaunt chest V-slit with damp tissue
  r.box('chest', 'tissue', [0, pChest[1] + 0.02 * s, pChest[2] + 0.115 * s], [0.065 * s, 0.14 * s, 0.028 * s]);
  // Shoulder candles on right shoulder
  const pShR = r.pos('shoulder_r');
  addCandle(r, 'shoulder_r', [pShR[0] - 0.03 * s, pShR[1] + 0.065 * s, pShR[2] + 0.01 * s], 0.07 * s, 0.012 * s);
  addCandle(r, 'shoulder_r', [pShR[0] - 0.07 * s, pShR[1] + 0.055 * s, pShR[2] - 0.01 * s], 0.05 * s, 0.010 * s);

  // Tattered oxblood penitent mantle, rope cincture & frayed skirt
  r.loft('pelvis', 'oxblood', [
    [pPelvis[1] - 0.66 * s, 0.24 * s, 0.17 * s, 0, 0.01 * s],
    [pPelvis[1] - 0.34 * s, 0.20 * s, 0.15 * s, 0, 0.005 * s],
    [pPelvis[1] + 0.02 * s, 0.16 * s, 0.12 * s, 0, 0],
  ], 7, false, true);
  // Jagged skirt tatters hanging around hem
  for (let i = 0; i < 6; i++) {
    const a = (i / 6) * Math.PI * 2 + 0.3;
    const tx = Math.sin(a) * 0.22 * s;
    const tz = Math.cos(a) * 0.16 * s;
    r.blade('pelvis', 'oxblood',
      [tx, pPelvis[1] - 0.60 * s, tz],
      [tx * 1.06, pPelvis[1] - (0.76 + (i % 2) * 0.06) * s, tz * 1.06],
      0.075 * s, 0.014 * s);
  }
  // Rope waist belt
  r.prism('pelvis', 'linen', [0, pPelvis[1] + 0.03 * s, 0], 0.165 * s, 0.165 * s, 0.032 * s, 7);

  // Bone-grafted forearms (wired chalky femurs along exposed forearms)
  for (const side of ['l', 'r']) {
    const dir = side === 'l' ? 1 : -1;
    const ua = r.pos(`upper_arm_${side}`);
    const fa = r.pos(`forearm_${side}`);
    const ha = r.pos(`hand_${side}`);
    // Ragged upper sleeve flare
    r.limb(`upper_arm_${side}`, 'oxblood', ua, fa, 0.088 * s, 0.074 * s, 6);
    // Exposed damp forearm tissue
    r.limb(`forearm_${side}`, 'tissue', fa, ha, 0.042 * s, 0.033 * s, 5);
    // Twin bone splints grafted to top & front of forearm
    r.limb(`forearm_${side}`, 'bone',
      addOffset(fa, dir * 0.02 * s, 0.032 * s, 0.015 * s),
      addOffset(ha, -dir * 0.01 * s, 0.026 * s, 0.012 * s),
      0.017 * s, 0.014 * s, 5);
    r.limb(`forearm_${side}`, 'bone',
      addOffset(fa, dir * 0.02 * s, -0.026 * s, 0.022 * s),
      addOffset(ha, -dir * 0.01 * s, -0.020 * s, 0.018 * s),
      0.015 * s, 0.012 * s, 5);
    // Iron wire shackles around forearm
    r.prism(`forearm_${side}`, 'iron', addOffset(fa, dir * 0.06 * s, 0, 0), 0.052 * s, 0.052 * s, 0.024 * s, 6, [0, 0, Math.PI / 2]);
    r.prism(`forearm_${side}`, 'iron', addOffset(ha, -dir * 0.03 * s, 0, 0), 0.046 * s, 0.046 * s, 0.022 * s, 6, [0, 0, Math.PI / 2]);
  }

  // Weapon: Chained bone scourge flail in right hand (weapon_r)
  const wR = r.pos('weapon_r');
  // Bone-capped handle
  r.limb('weapon_r', 'wood', addOffset(wR, 0, 0.09 * s, 0), addOffset(wR, 0, -0.14 * s, 0), 0.018 * s, 0.016 * s, 5);
  r.prism('weapon_r', 'bone', addOffset(wR, 0, 0.10 * s, 0), 0.028 * s, 0.022 * s, 0.035 * s, 5);
  // Sweeping chain + hooked bone femur weight
  const chainPts = [
    addOffset(wR, 0, -0.14 * s, 0),
    addOffset(wR, -0.04 * s, -0.32 * s, 0.05 * s),
    addOffset(wR, -0.07 * s, -0.50 * s, 0.08 * s),
    addOffset(wR, -0.04 * s, -0.66 * s, 0.05 * s),
  ];
  addChain(r, 'weapon_r', chainPts, 0.011 * s);
  const flailTop = chainPts[chainPts.length - 1];
  const flailBot = addOffset(flailTop, 0, -0.22 * s, 0.02 * s);
  r.limb('weapon_r', 'bone', flailTop, flailBot, 0.024 * s, 0.034 * s, 5);
  r.horn('weapon_r', 'bone', flailBot, [0.7, 0.3, 0.4], 0.11 * s, 0.018 * s, 0.5, 3, 4);
  r.horn('weapon_r', 'bone', flailBot, [-0.7, 0.3, -0.3], 0.11 * s, 0.018 * s, 0.5, 3, 4);

  return r.build();
}

// ---------------------------------------------------------------------------
// 2. Thurible-Cage Acolyte (ranged, ~1.85 m)
//    Domed brass/iron head-cage over hooded oxblood & verdigris-teal robe,
//    glowing ember chest rib-brazier, swinging smoking brass thurible censer.
// ---------------------------------------------------------------------------
function buildThuribleCageAcolyte() {
  const h = 1.85;
  const s = h / 1.85;
  const r = createHumanoidRig({
    name: 'thurible_cage_acolyte',
    height: h,
    torsoHunch: 0.055 * s,
    shoulderWidth: 0.21 * s,
    weakpointParent: 'chest',
    weakpointOffset: [0, 0.02 * s, 0.155 * s],
  });

  r.addHumanoidBase({
    coat: 'oxblood',
    skin: 'hide',
    trim: 'teal',
    boot: 'dark',
    bulk: 0.94,
    includeHead: true,
  });

  const pPelvis = r.pos('pelvis');
  const pChest = r.pos('chest');
  const pNeck = r.pos('neck');
  const pHead = r.pos('head');

  // Wax-sealed eyes on gaunt pale face inside head-cage
  r.box('head', 'wax', [pHead[0] - 0.032 * s, pHead[1] + 0.025 * s, pHead[2] + 0.095 * s], [0.026 * s, 0.026 * s, 0.016 * s]);
  r.box('head', 'wax', [pHead[0] + 0.032 * s, pHead[1] + 0.025 * s, pHead[2] + 0.095 * s], [0.026 * s, 0.026 * s, 0.016 * s]);
  // Inner oxblood hood/cowl framing the face
  r.loft('head', 'oxblood', [
    [pHead[1] - 0.10 * s, 0.105 * s, 0.110 * s, pHead[0], pHead[2] - 0.02 * s],
    [pHead[1] + 0.04 * s, 0.112 * s, 0.118 * s, pHead[0], pHead[2] - 0.02 * s],
    [pHead[1] + 0.16 * s, 0.095 * s, 0.100 * s, pHead[0], pHead[2] - 0.02 * s],
  ], 6);

  // Iconic domed iron/brass birdcage encapsulating the head (lineup.png #2)
  const cageCtr = [pHead[0], pHead[1] + 0.06 * s, pHead[2] + 0.005 * s];
  r.cage('head', 'brass', cageCtr, 0.155 * s, 0.195 * s, 0.165 * s, 6, 0.011 * s);
  // Heavy iron base collar & top finial ring of the head-cage
  r.prism('head', 'iron', [cageCtr[0], cageCtr[1] - 0.195 * s, cageCtr[2]], 0.132 * s, 0.138 * s, 0.034 * s, 6);
  r.prism('head', 'brass', [cageCtr[0], cageCtr[1] + 0.22 * s, cageCtr[2]], 0.035 * s, 0.012 * s, 0.065 * s, 6);
  r.prism('head', 'brass', [cageCtr[0], cageCtr[1] + 0.275 * s, cageCtr[2]], 0.032 * s, 0.032 * s, 0.016 * s, 6, [Math.PI / 2, 0, 0]);

  // Verdigris teal-patinated scalloped mantle/shawl over shoulders
  r.loft('chest', 'teal', [
    [pChest[1] - 0.06 * s, 0.27 * s, 0.18 * s, 0, pChest[2]],
    [pChest[1] + 0.10 * s, 0.26 * s, 0.17 * s, 0, pChest[2]],
    [pNeck[1] + 0.02 * s, 0.14 * s, 0.13 * s, 0, pNeck[2]],
  ], 7, false, true);
  // Draped neck chain across mantle
  addChain(r, 'chest', [
    [-0.14 * s, pNeck[1] - 0.02 * s, pNeck[2] + 0.08 * s],
    [-0.06 * s, pChest[1] + 0.08 * s, pChest[2] + 0.16 * s],
    [0.06 * s, pChest[1] + 0.08 * s, pChest[2] + 0.16 * s],
    [0.14 * s, pNeck[1] - 0.02 * s, pNeck[2] + 0.08 * s],
  ], 0.009 * s);

  // Chest-mounted brass rib-harness holding glowing ember-heart censer weakpoint
  const wp = r.pos('weakpoint');
  r.cage('weakpoint', 'brass', wp, 0.072 * s, 0.082 * s, 0.062 * s, 6, 0.008 * s);
  r.prism('weakpoint', 'ember', wp, 0.044 * s, 0.032 * s, 0.085 * s, 6);

  // Long sweeping oxblood penitent robe with teal patina hems
  r.loft('pelvis', 'oxblood', [
    [0.08 * s, 0.30 * s, 0.22 * s, 0, 0.01 * s],
    [pPelvis[1] - 0.42 * s, 0.24 * s, 0.18 * s, 0, 0.005 * s],
    [pPelvis[1] + 0.05 * s, 0.17 * s, 0.14 * s, 0, 0],
  ], 7, false, true);
  // Teal verdigris hem patches & hanging belt phial
  for (let i = 0; i < 5; i++) {
    const a = (i / 5) * Math.PI * 2 + 0.2;
    r.blade('pelvis', 'teal',
      [Math.sin(a) * 0.27 * s, 0.22 * s, Math.cos(a) * 0.20 * s],
      [Math.sin(a) * 0.31 * s, 0.04 * s, Math.cos(a) * 0.23 * s],
      0.085 * s, 0.016 * s);
  }
  r.prism('pelvis', 'linen', [0, pPelvis[1] + 0.04 * s, 0], 0.18 * s, 0.18 * s, 0.03 * s, 7);
  r.phial('pelvis', 'glass', [0.16 * s, pPelvis[1] - 0.10 * s, 0.12 * s], 0.034 * s, 0.11 * s, [0.1, 0, -0.2], 'ember');

  // Wide bell-sleeves on forearms
  for (const side of ['l', 'r']) {
    const dir = side === 'l' ? 1 : -1;
    const ua = r.pos(`upper_arm_${side}`);
    const fa = r.pos(`forearm_${side}`);
    const ha = r.pos(`hand_${side}`);
    r.limb(`upper_arm_${side}`, 'oxblood', ua, fa, 0.092 * s, 0.088 * s, 6);
    r.limb(`forearm_${side}`, 'oxblood', fa, ha, 0.095 * s, 0.115 * s, 6);
    r.veil(`forearm_${side}`, 'teal', addOffset(fa, dir * 0.14 * s, -0.04 * s, 0), 0.14 * s, 0.09 * s, 0.24 * s, 0.04 * s);
  }

  // Weapon: Swinging smoking brass thurible cage censer in right hand (weapon_r)
  const wR = r.pos('weapon_r');
  const censerY = wR[1] - 0.44 * s;
  const censerCtr = [wR[0], censerY, wR[2] + 0.02 * s];
  // Top grip ring + 3 suspension chains
  r.prism('weapon_r', 'brass', wR, 0.032 * s, 0.032 * s, 0.014 * s, 6, [0, 0, Math.PI / 2]);
  for (let i = 0; i < 3; i++) {
    const a = (i / 3) * Math.PI * 2;
    r.limb('weapon_r', 'iron', wR, [censerCtr[0] + Math.sin(a) * 0.075 * s, censerY + 0.11 * s, censerCtr[2] + Math.cos(a) * 0.075 * s], 0.007 * s, 0.007 * s, 4);
  }
  // Ornate domed brass thurible cage with glowing ember core
  r.loft('weapon_r', 'brass', [
    [censerY - 0.13 * s, 0.016 * s, 0.016 * s, censerCtr[0], censerCtr[2]],
    [censerY - 0.06 * s, 0.095 * s, 0.095 * s, censerCtr[0], censerCtr[2]],
    [censerY - 0.01 * s, 0.110 * s, 0.110 * s, censerCtr[0], censerCtr[2]],
  ], 7);
  r.cage('weapon_r', 'brass', [censerCtr[0], censerY + 0.055 * s, censerCtr[2]], 0.095 * s, 0.068 * s, 0.095 * s, 6, 0.009 * s);
  r.prism('weapon_r', 'ember', [censerCtr[0], censerY + 0.045 * s, censerCtr[2]], 0.062 * s, 0.048 * s, 0.085 * s, 6);
  r.loft('weapon_r', 'brass', [
    [censerY + 0.115 * s, 0.098 * s, 0.098 * s, censerCtr[0], censerCtr[2]],
    [censerY + 0.185 * s, 0.036 * s, 0.036 * s, censerCtr[0], censerCtr[2]],
    [censerY + 0.22 * s, 0.012 * s, 0.012 * s, censerCtr[0], censerCtr[2]],
  ], 7);

  return r.build();
}

// ---------------------------------------------------------------------------
// 3. Rib-Bolted Halberdier (duelist, ~2.02 m)
//    Tall upright sentinel, tarnished brass braces bolted into exposed
//    chalky ribcage, wax-sealed bandage blindfold, ornate reliquary halberd.
// ---------------------------------------------------------------------------
function buildRibBoltedHalberdier() {
  const h = 2.02;
  const s = h / 1.85;
  const r = createHumanoidRig({
    name: 'rib_bolted_halberdier',
    height: h,
    torsoHunch: 0.018 * s,
    shoulderWidth: 0.215 * s,
    weakpointParent: 'chest',
    weakpointOffset: [0, -0.02 * s, 0.135 * s],
  });

  r.addHumanoidBase({
    coat: 'tissue',
    skin: 'hide',
    trim: 'oxblood',
    boot: 'iron',
    bulk: 0.96,
    includeHead: true,
  });

  const pPelvis = r.pos('pelvis');
  const pSpine = r.pos('spine');
  const pChest = r.pos('chest');
  const pNeck = r.pos('neck');
  const pHead = r.pos('head');

  // Wax-sealed surgical bandage blindfold around head (hero_duelist.png)
  r.loft('head', 'linen', [
    [pHead[1] - 0.02 * s, 0.104 * s, 0.118 * s, pHead[0], pHead[2]],
    [pHead[1] + 0.06 * s, 0.108 * s, 0.122 * s, pHead[0], pHead[2]],
    [pHead[1] + 0.14 * s, 0.096 * s, 0.108 * s, pHead[0], pHead[2]],
  ], 6);
  // Twin crimson stamped wax seals over eyes + hanging bandage tails
  r.prism('head', 'oxblood', [pHead[0] - 0.036 * s, pHead[1] + 0.035 * s, pHead[2] + 0.118 * s], 0.022 * s, 0.022 * s, 0.014 * s, 6, [Math.PI / 2, 0, 0]);
  r.prism('head', 'oxblood', [pHead[0] + 0.036 * s, pHead[1] + 0.035 * s, pHead[2] + 0.118 * s], 0.022 * s, 0.022 * s, 0.014 * s, 6, [Math.PI / 2, 0, 0]);
  r.ribbon('head', 'linen', [
    [pHead[0] - 0.08 * s, pHead[1] - 0.01 * s, pHead[2] + 0.05 * s],
    [pHead[0] - 0.09 * s, pHead[1] - 0.14 * s, pHead[2] + 0.07 * s],
  ], 0.032 * s, 0.008 * s);
  r.ribbon('head', 'linen', [
    [pHead[0] + 0.07 * s, pHead[1] - 0.01 * s, pHead[2] + 0.06 * s],
    [pHead[0] + 0.08 * s, pHead[1] - 0.12 * s, pHead[2] + 0.08 * s],
  ], 0.028 * s, 0.008 * s);

  // Torn oxblood & verdigris-teal shoulder surcoat framing the exposed chest
  r.box('chest', 'oxblood', [0, pChest[1] + 0.02 * s, pChest[2] - 0.10 * s], [0.36 * s, 0.34 * s, 0.07 * s]);
  for (const dir of [-1, 1]) {
    r.box('chest', 'oxblood', [dir * 0.18 * s, pChest[1] + 0.05 * s, pChest[2] + 0.01 * s], [0.09 * s, 0.28 * s, 0.21 * s]);
    r.veil('chest', 'teal', [dir * 0.20 * s, pChest[1] + 0.12 * s, pChest[2] + 0.02 * s], 0.12 * s, 0.08 * s, 0.26 * s, 0.05 * s);
  }

  // Riveted tarnished-brass yoke & rib-brace harness bolted across torso
  r.box('chest', 'brass', [0, pChest[1] + 0.11 * s, pChest[2] + 0.132 * s], [0.25 * s, 0.068 * s, 0.034 * s]);
  for (const dir of [-1, 1]) {
    // Vertical brass shoulder straps
    r.box('chest', 'brass', [dir * 0.105 * s, pChest[1] + 0.16 * s, pChest[2] + 0.06 * s], [0.044 * s, 0.14 * s, 0.20 * s]);
    // Protruding surgical iron bolts on shoulders & flanks
    r.prism('chest', 'iron', [dir * 0.13 * s, pChest[1] + 0.23 * s, pChest[2] + 0.04 * s], 0.014 * s, 0.004 * s, 0.075 * s, 4, [0, 0, -dir * 0.35]);
    r.prism('chest', 'iron', [dir * 0.17 * s, pChest[1] - 0.04 * s, pChest[2] + 0.09 * s], 0.012 * s, 0.004 * s, 0.07 * s, 4, [0, 0, -dir * 1.1]);
  }

  // Exposed chalky bone ribcage (5 pairs arching across damp tissue sternum)
  const ribTopY = pChest[1] + 0.055 * s;
  for (let i = 0; i < 5; i++) {
    const ry = ribTopY - i * 0.042 * s;
    const span = (0.145 - i * 0.008) * s;
    const fwd = pChest[2] + (0.125 - i * 0.004) * s;
    for (const dir of [-1, 1]) {
      const pOuter = [dir * span, ry + 0.01 * s, pChest[2] + 0.02 * s];
      const pMid = [dir * span * 0.82, ry, fwd];
      const pInner = [dir * 0.026 * s, ry - 0.006 * s, fwd + 0.012 * s];
      r.limb('chest', 'bone', pOuter, pMid, 0.013 * s, 0.012 * s, 4);
      r.limb('chest', 'bone', pMid, pInner, 0.012 * s, 0.010 * s, 4);
    }
  }
  // Central bone sternum & weakpoint damp cavity
  r.limb('chest', 'bone', [0, ribTopY + 0.02 * s, pChest[2] + 0.132 * s], [0, ribTopY - 0.16 * s, pChest[2] + 0.118 * s], 0.020 * s, 0.014 * s, 5);
  r.box('weakpoint', 'tissue', r.pos('weakpoint'), [0.068 * s, 0.12 * s, 0.028 * s]);

  // Split tattered oxblood skirt / tabard over armored shins
  r.veil('pelvis', 'oxblood', [0, pPelvis[1] + 0.03 * s, 0.11 * s], 0.24 * s, 0.29 * s, 0.68 * s, 0.045 * s);
  r.veil('pelvis', 'oxblood', [0, pPelvis[1] + 0.03 * s, -0.11 * s], 0.25 * s, 0.30 * s, 0.70 * s, 0.045 * s);
  r.veil('pelvis', 'teal', [-0.14 * s, pPelvis[1] + 0.01 * s, 0.04 * s], 0.11 * s, 0.15 * s, 0.54 * s, 0.035 * s);
  r.prism('pelvis', 'brass', [0, pPelvis[1] + 0.04 * s, 0], 0.175 * s, 0.175 * s, 0.04 * s, 7);

  // Arms: oxblood upper sleeves + iron/teal vambraces
  for (const side of ['l', 'r']) {
    const ua = r.pos(`upper_arm_${side}`);
    const fa = r.pos(`forearm_${side}`);
    const ha = r.pos(`hand_${side}`);
    r.limb(`upper_arm_${side}`, 'oxblood', ua, fa, 0.072 * s, 0.058 * s, 6);
    r.limb(`forearm_${side}`, 'iron', fa, ha, 0.058 * s, 0.046 * s, 6);
    r.limb(`hand_${side}`, 'iron', ha, r.pos(`weapon_${side}`), 0.042 * s, 0.032 * s, 5);
  }

  // Weapon: Tall ornate reliquary halberd in right hand (weapon_r)
  const wR = r.pos('weapon_r');
  const haftBot = addOffset(wR, 0, -0.92 * s, 0);
  const haftTop = addOffset(wR, 0, 0.88 * s, 0);
  r.limb('weapon_r', 'wood', haftBot, haftTop, 0.020 * s, 0.022 * s, 6);
  // Butt spike & brass socket collar
  r.blade('weapon_r', 'iron', haftBot, addOffset(haftBot, 0, -0.16 * s, 0), 0.036 * s, 0.016 * s);
  r.prism('weapon_r', 'brass', addOffset(haftTop, 0, -0.08 * s, 0), 0.032 * s, 0.034 * s, 0.16 * s, 6);
  // Top spear point
  r.blade('weapon_r', 'iron', addOffset(haftTop, 0, -0.02 * s, 0), addOffset(haftTop, 0, 0.36 * s, 0), 0.075 * s, 0.018 * s);
  // Wide crescent axe blade (angled toward -X/+Z so silhouette reads boldly from front & 3/4)
  const axeBase = addOffset(haftTop, -0.02 * s, -0.06 * s, 0.01 * s);
  r.blade('weapon_r', 'iron', axeBase, addOffset(axeBase, -0.22 * s, 0.15 * s, 0.12 * s), 0.15 * s, 0.018 * s, 0.18);
  r.blade('weapon_r', 'iron', axeBase, addOffset(axeBase, -0.20 * s, -0.15 * s, 0.10 * s), 0.14 * s, 0.018 * s, -0.18);
  // Back armor-piercing fluke hook (facing +X/-Z)
  r.horn('weapon_r', 'iron', addOffset(haftTop, 0.02 * s, -0.04 * s, -0.01 * s), [0.9, 0.15, -0.4], 0.20 * s, 0.024 * s, 0.45, 3, 4);

  return r.build();
}

// ---------------------------------------------------------------------------
// 4. Iron-Maiden Carrier (brute, ~2.18 m)
//    Broad-shouldered hulk, spiked hinged brass iron-maiden reliquary torso
//    shell with open door revealing crossed bones & tissue, chained maul.
// ---------------------------------------------------------------------------
function buildIronMaidenCarrier() {
  const h = 2.18;
  const s = h / 1.85;
  const r = createHumanoidRig({
    name: 'iron_maiden_carrier',
    height: h,
    torsoHunch: 0.035 * s,
    hipWidth: 0.14 * s,
    shoulderWidth: 0.285 * s,
    upperArmLength: 0.31 * s,
    forearmLength: 0.29 * s,
    weakpointParent: 'chest',
    weakpointOffset: [0.01 * s, -0.04 * s, 0.08 * s],
  });

  r.addHumanoidBase({
    coat: 'oxblood',
    skin: 'hide',
    trim: 'oxblood',
    boot: 'hide',
    bulk: 1.32,
    includeHead: true,
  });

  const pPelvis = r.pos('pelvis');
  const pChest = r.pos('chest');
  const pNeck = r.pos('neck');
  const pHead = r.pos('head');

  // Heavy brutal brow & iron collar bolts
  r.box('head', 'hide', [pHead[0], pHead[1] + 0.055 * s, pHead[2] + 0.08 * s], [0.15 * s, 0.045 * s, 0.07 * s]);
  r.box('head', 'dark', [pHead[0], pHead[1] + 0.02 * s, pHead[2] + 0.095 * s], [0.11 * s, 0.026 * s, 0.03 * s]);

  // Spiked brass/iron shoulder ridges
  for (const dir of [-1, 1]) {
    for (let k = 0; k < 3; k++) {
      const sx = dir * (0.14 + k * 0.065) * s;
      const sy = pChest[1] + (0.20 - k * 0.02) * s;
      r.prism('chest', 'brass', [sx, sy + 0.045 * s, pChest[2]], 0.020 * s, 0.004 * s, 0.095 * s, 4, [0, 0, -dir * (0.15 + k * 0.2)]);
    }
  }

  // Massive hinged brass & iron-maiden reliquary torso shell
  const cageY = pChest[1] - 0.04 * s;
  const cageZ = pChest[2] + 0.03 * s;
  const cw = 0.24 * s;  // half-width
  const ch = 0.25 * s;  // half-height
  const cd = 0.16 * s;  // half-depth

  // Heavy brass top & bottom cornice frames
  r.box('chest', 'brass', [0, cageY + ch, cageZ], [cw * 2.15, 0.042 * s, cd * 2.1]);
  r.box('chest', 'brass', [0, cageY - ch, cageZ], [cw * 2.15, 0.042 * s, cd * 2.1]);
  // Spikes along top & bottom cornice edges
  for (let i = -2; i <= 2; i++) {
    r.prism('chest', 'brass', [i * 0.095 * s, cageY + ch + 0.055 * s, cageZ + cd * 0.85], 0.016 * s, 0.003 * s, 0.08 * s, 4);
    r.prism('chest', 'brass', [i * 0.095 * s, cageY - ch - 0.055 * s, cageZ + cd * 0.85], 0.016 * s, 0.003 * s, 0.08 * s, 4, [Math.PI, 0, 0]);
  }
  // Rear iron backing plate & side corner posts
  r.box('chest', 'iron', [0, cageY, cageZ - cd * 0.9], [cw * 2.0, ch * 2.0, 0.04 * s]);
  for (const sx of [-1, 1]) {
    for (const sz of [-1, 1]) {
      r.box('chest', 'brass', [sx * cw, cageY, cageZ + sz * cd], [0.032 * s, ch * 2.0, 0.032 * s]);
    }
  }
  // Left closed gate vertical cage bars (-X side)
  for (let i = 0; i < 4; i++) {
    const bx = (-0.20 + i * 0.068) * s;
    r.limb('chest', 'iron', [bx, cageY - ch, cageZ + cd], [bx, cageY + ch, cageZ + cd], 0.011 * s, 0.011 * s, 4);
  }
  // Swung-open hinged brass iron-maiden door on +X side (signature silhouette!)
  const doorHingeX = cw;
  const doorHingeZ = cageZ + cd;
  const doorLen = cw * 0.95;
  const doorEndX = doorHingeX + 0.08 * s;
  const doorEndZ = doorHingeZ + doorLen * 0.92;
  // Top, bottom & outer frame of open door
  r.limb('chest', 'brass', [doorHingeX, cageY + ch * 0.92, doorHingeZ], [doorEndX, cageY + ch * 0.92, doorEndZ], 0.016 * s, 0.016 * s, 4);
  r.limb('chest', 'brass', [doorHingeX, cageY - ch * 0.92, doorHingeZ], [doorEndX, cageY - ch * 0.92, doorEndZ], 0.016 * s, 0.016 * s, 4);
  r.limb('chest', 'brass', [doorEndX, cageY - ch * 0.92, doorEndZ], [doorEndX, cageY + ch * 0.92, doorEndZ], 0.016 * s, 0.016 * s, 4);
  // Door bars & inward iron-maiden spikes
  for (let k = 1; k <= 3; k++) {
    const t = k / 4;
    const dx = doorHingeX + (doorEndX - doorHingeX) * t;
    const dz = doorHingeZ + (doorEndZ - doorHingeZ) * t;
    r.limb('chest', 'iron', [dx, cageY - ch * 0.9, dz], [dx, cageY + ch * 0.9, dz], 0.009 * s, 0.009 * s, 4);
  }
  for (let k = -1; k <= 1; k++) {
    r.prism('chest', 'iron', [doorEndX + 0.04 * s, cageY + k * 0.12 * s, doorEndZ - 0.04 * s], 0.014 * s, 0.003 * s, 0.085 * s, 4, [0, 0, -Math.PI / 2]);
  }

  // Damp interior torso cavity + crossed chalky bones inside the cage (weakpoint)
  r.box('weakpoint', 'tissue', r.pos('weakpoint'), [0.18 * s, 0.34 * s, 0.05 * s]);
  r.limb('chest', 'bone', [-0.15 * s, cageY - 0.16 * s, cageZ + cd * 0.55], [0.14 * s, cageY + 0.16 * s, cageZ + cd * 0.55], 0.022 * s, 0.022 * s, 5);
  r.limb('chest', 'bone', [0.14 * s, cageY - 0.16 * s, cageZ + cd * 0.55], [-0.15 * s, cageY + 0.16 * s, cageZ + cd * 0.55], 0.022 * s, 0.022 * s, 5);
  r.limb('chest', 'bone', [0, cageY - 0.19 * s, cageZ + cd * 0.45], [0, cageY + 0.19 * s, cageZ + cd * 0.45], 0.024 * s, 0.024 * s, 5);

  // Muscular bare arms with heavy iron wrist manacles
  for (const side of ['l', 'r']) {
    const dir = side === 'l' ? 1 : -1;
    const ua = r.pos(`upper_arm_${side}`);
    const fa = r.pos(`forearm_${side}`);
    const ha = r.pos(`hand_${side}`);
    r.limb(`upper_arm_${side}`, 'hide', ua, fa, 0.095 * s, 0.078 * s, 6);
    r.limb(`forearm_${side}`, 'hide', fa, ha, 0.076 * s, 0.058 * s, 6);
    r.prism(`forearm_${side}`, 'iron', addOffset(ha, -dir * 0.04 * s, 0, 0), 0.068 * s, 0.068 * s, 0.042 * s, 6, [0, 0, Math.PI / 2]);
  }

  // Torn oxblood loincloth & waist apron over heavy muscular legs
  r.veil('pelvis', 'oxblood', [0, pPelvis[1] + 0.02 * s, 0.13 * s], 0.28 * s, 0.34 * s, 0.58 * s, 0.05 * s);
  r.veil('pelvis', 'oxblood', [0, pPelvis[1] + 0.02 * s, -0.13 * s], 0.30 * s, 0.36 * s, 0.60 * s, 0.05 * s);
  for (const side of ['l', 'r']) {
    const th = r.pos(`thigh_${side}`);
    const kn = r.pos(`shin_${side}`);
    r.limb(`thigh_${side}`, 'hide', th, kn, 0.112 * s, 0.084 * s, 6);
  }

  // Weapon: Heavy chained ossuary maul in right hand (weapon_r)
  const wR = r.pos('weapon_r');
  const maulTop = addOffset(wR, 0, 0.38 * s, 0);
  const maulBot = addOffset(wR, 0, -0.78 * s, 0);
  r.limb('weapon_r', 'wood', maulTop, maulBot, 0.028 * s, 0.032 * s, 6);
  // Massive spiked iron & bone reliquary maul head at bottom end
  const headCtr = addOffset(maulBot, 0, -0.06 * s, 0);
  r.prism('weapon_r', 'iron', headCtr, 0.115 * s, 0.095 * s, 0.26 * s, 6);
  r.prism('weapon_r', 'brass', addOffset(headCtr, 0, 0.11 * s, 0), 0.125 * s, 0.110 * s, 0.038 * s, 6);
  r.prism('weapon_r', 'brass', addOffset(headCtr, 0, -0.11 * s, 0), 0.110 * s, 0.125 * s, 0.038 * s, 6);
  // Radial spikes & strapped bone femurs on maul head
  for (let i = 0; i < 6; i++) {
    const a = (i / 6) * Math.PI * 2;
    const sx = Math.sin(a), sz = Math.cos(a);
    r.limb('weapon_r', 'bone',
      [headCtr[0] + sx * 0.10 * s, headCtr[1] - 0.11 * s, headCtr[2] + sz * 0.10 * s],
      [headCtr[0] + sx * 0.10 * s, headCtr[1] + 0.11 * s, headCtr[2] + sz * 0.10 * s],
      0.018 * s, 0.018 * s, 4);
    r.limb('weapon_r', 'iron',
      [headCtr[0] + sx * 0.11 * s, headCtr[1], headCtr[2] + sz * 0.11 * s],
      [headCtr[0] + sx * 0.19 * s, headCtr[1], headCtr[2] + sz * 0.19 * s],
      0.018 * s, 0.003 * s, 4);
  }
  // Draped chain from maul head to wrist
  addChain(r, 'weapon_r', [
    addOffset(headCtr, 0.06 * s, 0.14 * s, 0.06 * s),
    addOffset(wR, 0.08 * s, -0.40 * s, 0.09 * s),
    addOffset(wR, 0.02 * s, -0.04 * s, 0.04 * s),
  ], 0.011 * s);

  return r.build();
}

// ---------------------------------------------------------------------------
// 5. Ossuary Confessor (boss, ~2.25 m body + gilded crown to ~2.52 m)
//    Gilded iron/brass crown over wax-sealed gaunt face, hollow brass-caged
//    torso with suspended glowing `ember` pendulum heart weakpoint, frayed
//    oxblood vestments with teal-patinated stoles, bone crozier-spear & keys.
// ---------------------------------------------------------------------------
function buildOssuaryConfessor() {
  const h = 2.25;
  const s = h / 1.85;
  const r = createHumanoidRig({
    name: 'ossuary_confessor',
    height: h,
    torsoHunch: 0.015 * s,
    shoulderWidth: 0.23 * s,
    weakpointParent: 'chest',
    weakpointOffset: [0, 0.015 * s, 0.065 * s],
  });

  const pPelvis = r.pos('pelvis');
  const pSpine = r.pos('spine');
  const pChest = r.pos('chest');
  const pNeck = r.pos('neck');
  const pHead = r.pos('head');

  // Build custom hollow-torso ecclesiastical body (do NOT fill chest solid so the cage is truly hollow!)
  // Pelvis & floor-length sweeping oxblood vestments
  r.loft('pelvis', 'oxblood', [
    [0.02 * s, 0.36 * s, 0.26 * s, 0, 0],
    [pPelvis[1] - 0.50 * s, 0.27 * s, 0.20 * s, 0, 0],
    [pPelvis[1] + 0.06 * s, 0.18 * s, 0.14 * s, 0, 0],
  ], 8, false, true);
  // Subtle feet peeking from robe hem
  for (const side of ['l', 'r']) {
    const ft = r.pos(`foot_${side}`);
    const th = r.pos(`thigh_${side}`);
    const kn = r.pos(`shin_${side}`);
    r.limb(`thigh_${side}`, 'dark', th, kn, 0.065 * s, 0.05 * s, 5);
    r.limb(`shin_${side}`, 'bone', kn, ft, 0.048 * s, 0.036 * s, 5);
    r.box(`foot_${side}`, 'bone', [ft[0], ft[1] * 0.45, ft[2] + 0.045 * s], [0.08 * s, 0.055 * s, 0.18 * s]);
  }

  // Spine & recessed rear ribcage column (keeps front torso completely hollow!)
  r.loft('spine', 'oxblood', [
    [pPelvis[1] + 0.04 * s, 0.175 * s, 0.135 * s, 0, 0],
    [pSpine[1] + 0.06 * s, 0.165 * s, 0.125 * s, 0, pSpine[2]],
  ], 7);
  // Recessed dark spine column behind the open heart cage
  r.limb('chest', 'bone', [0, pSpine[1] + 0.02 * s, pChest[2] - 0.085 * s], [0, pNeck[1], pNeck[2] - 0.065 * s], 0.036 * s, 0.030 * s, 6);
  // Rear oxblood robe cape backing (behind the spine so silhouette is monumental)
  r.veil('chest', 'oxblood', [0, pNeck[1] - 0.02 * s, pChest[2] - 0.13 * s], 0.42 * s, 0.56 * s, 1.38 * s, 0.05 * s);

  // Iconic HOLLOW BRASS-CAGED THORAX (arched gothic ribs + upper/lower reliquary collars)
  const cageCtr = [0, pChest[1] + 0.015 * s, pChest[2] + 0.03 * s];
  r.cage('chest', 'brass', cageCtr, 0.175 * s, 0.195 * s, 0.135 * s, 6, 0.013 * s);
  // Ornate brass clavicle yoke & abdominal reliquary girdle framing the open cage
  r.prism('chest', 'brass', [0, cageCtr[1] + 0.195 * s, cageCtr[2]], 0.155 * s, 0.125 * s, 0.045 * s, 6);
  r.prism('chest', 'brass', [0, cageCtr[1] - 0.195 * s, cageCtr[2]], 0.165 * s, 0.155 * s, 0.055 * s, 6);
  // Curved chalky bone ribs weaving along the outer flanks of the brass cage
  for (let i = 0; i < 4; i++) {
    const ry = cageCtr[1] + (0.11 - i * 0.065) * s;
    for (const dir of [-1, 1]) {
      r.limb('chest', 'bone',
        [dir * 0.11 * s, ry, cageCtr[2] - 0.09 * s],
        [dir * 0.185 * s, ry - 0.01 * s, cageCtr[2] + 0.02 * s],
        0.012 * s, 0.011 * s, 4);
      r.limb('chest', 'bone',
        [dir * 0.185 * s, ry - 0.01 * s, cageCtr[2] + 0.02 * s],
        [dir * 0.125 * s, ry - 0.02 * s, cageCtr[2] + 0.11 * s],
        0.011 * s, 0.009 * s, 4);
    }
  }

  // SUSPENDED GLOWING EMBER PENDULUM HEART (boss centerpiece weakpoint!)
  const wp = r.pos('weakpoint');
  // Suspension chain from upper collar + lower anchor chains
  r.limb('weakpoint', 'iron', [wp[0], wp[1] + 0.18 * s, wp[2]], [wp[0], wp[1] + 0.06 * s, wp[2]], 0.008 * s, 0.008 * s, 4);
  r.limb('weakpoint', 'iron', [wp[0] - 0.03 * s, wp[1] - 0.05 * s, wp[2]], [wp[0] - 0.11 * s, wp[1] - 0.17 * s, wp[2] + 0.02 * s], 0.006 * s, 0.006 * s, 4);
  r.limb('weakpoint', 'iron', [wp[0] + 0.03 * s, wp[1] - 0.05 * s, wp[2]], [wp[0] + 0.11 * s, wp[1] - 0.17 * s, wp[2] + 0.02 * s], 0.006 * s, 0.006 * s, 4);
  // Faceted glowing ember pendulum heart loft
  r.loft('weakpoint', 'ember', [
    [wp[1] - 0.095 * s, 0.012 * s, 0.012 * s, wp[0], wp[2]],
    [wp[1] - 0.035 * s, 0.052 * s, 0.048 * s, wp[0], wp[2]],
    [wp[1] + 0.028 * s, 0.068 * s, 0.058 * s, wp[0], wp[2]],
    [wp[1] + 0.072 * s, 0.042 * s, 0.038 * s, wp[0], wp[2]],
  ], 7);
  // Brass crown cap atop the pendulum heart
  r.prism('weakpoint', 'brass', [wp[0], wp[1] + 0.082 * s, wp[2]], 0.034 * s, 0.022 * s, 0.028 * s, 6);

  // Ornate teal-patinated & brass-edged liturgical stole strips + bone shoulder pauldrons
  for (const dir of [-1, 1]) {
    // Broad brass/teal shoulder pauldron
    r.box('chest', 'teal', [dir * 0.21 * s, pChest[1] + 0.16 * s, pChest[2] + 0.02 * s], [0.11 * s, 0.07 * s, 0.18 * s], [0, 0, -dir * 0.18]);
    r.box('chest', 'brass', [dir * 0.21 * s, pChest[1] + 0.19 * s, pChest[2] + 0.02 * s], [0.12 * s, 0.025 * s, 0.19 * s], [0, 0, -dir * 0.18]);
    // Grafted bone shoulder crest
    r.horn('chest', 'bone', [dir * 0.23 * s, pChest[1] + 0.17 * s, pChest[2]], [dir * 0.7, 0.6, 0.1], 0.12 * s, 0.024 * s, 0.4, 3, 5);
    // Long vertical stole strips hanging down the front of the robe
    r.veil('chest', 'teal', [dir * 0.17 * s, pChest[1] + 0.15 * s, pChest[2] + 0.135 * s], 0.072 * s, 0.082 * s, 1.02 * s, 0.022 * s);
    r.ribbon('chest', 'brass', [
      [dir * 0.17 * s, pChest[1] + 0.15 * s, pChest[2] + 0.148 * s],
      [dir * 0.17 * s, pPelvis[1] - 0.36 * s, pChest[2] + 0.165 * s],
    ], 0.022 * s, 0.012 * s);
  }
  // Draped waist chains on robe
  addChain(r, 'pelvis', [
    [-0.18 * s, pPelvis[1] + 0.06 * s, 0.13 * s],
    [-0.06 * s, pPelvis[1] - 0.04 * s, 0.18 * s],
    [0.08 * s, pPelvis[1] - 0.02 * s, 0.18 * s],
    [0.18 * s, pPelvis[1] + 0.06 * s, 0.13 * s],
  ], 0.010 * s);

  // Neck, gaunt pale wax-sealed face, oxblood liturgical hood & GILDED IRON/BRASS CROWN
  r.limb('neck', 'bone', [pNeck[0], pNeck[1] - 0.02 * s, pNeck[2]], [pHead[0], pHead[1] - 0.04 * s, pHead[2]], 0.052 * s, 0.046 * s, 6);
  // Gaunt ascetic pale face
  r.loft('head', 'porcelain', [
    [pHead[1] - 0.095 * s, 0.062 * s, 0.074 * s, pHead[0], pHead[2] + 0.01 * s],
    [pHead[1] + 0.01 * s, 0.086 * s, 0.102 * s, pHead[0], pHead[2] + 0.01 * s],
    [pHead[1] + 0.115 * s, 0.078 * s, 0.092 * s, pHead[0], pHead[2] + 0.01 * s],
  ], 6);
  // Dark wax-sealed eye sockets with weeping dark-wax tear streaks
  for (const dir of [-1, 1]) {
    r.box('head', 'dark', [pHead[0] + dir * 0.032 * s, pHead[1] + 0.032 * s, pHead[2] + 0.102 * s], [0.026 * s, 0.022 * s, 0.016 * s]);
    r.limb('head', 'dark',
      [pHead[0] + dir * 0.032 * s, pHead[1] + 0.020 * s, pHead[2] + 0.102 * s],
      [pHead[0] + dir * 0.036 * s, pHead[1] - 0.048 * s, pHead[2] + 0.092 * s],
      0.008 * s, 0.004 * s, 4);
  }
  // Oxblood hood framing the face
  r.loft('head', 'oxblood', [
    [pHead[1] - 0.11 * s, 0.115 * s, 0.115 * s, pHead[0], pHead[2] - 0.025 * s],
    [pHead[1] + 0.02 * s, 0.125 * s, 0.122 * s, pHead[0], pHead[2] - 0.025 * s],
    [pHead[1] + 0.14 * s, 0.105 * s, 0.108 * s, pHead[0], pHead[2] - 0.02 * s],
  ], 6);
  // Towering spiked gilded brass/iron crown (hero_boss.png)
  const crownY = pHead[1] + 0.125 * s;
  r.loft('head', 'brass', [
    [crownY, 0.106 * s, 0.112 * s, pHead[0], pHead[2] - 0.005 * s],
    [crownY + 0.075 * s, 0.122 * s, 0.128 * s, pHead[0], pHead[2] - 0.005 * s],
  ], 8);
  // 7 sharp gothic crown spires (tallest in front center)
  for (let i = 0; i < 7; i++) {
    const a = (i / 7) * Math.PI * 2;
    const isFront = Math.cos(a) > 0.85;
    const spireH = (isFront ? 0.145 : 0.095 + (i % 2) * 0.025) * s;
    const sx = pHead[0] + Math.sin(a) * 0.114 * s;
    const sz = pHead[2] - 0.005 * s + Math.cos(a) * 0.120 * s;
    r.blade('head', 'brass', [sx, crownY + 0.065 * s, sz], [sx * 1.08, crownY + 0.065 * s + spireH, sz * 1.05], 0.044 * s, 0.016 * s);
  }

  // Arms: tattered oxblood sleeves, exposed bone-splinted forearms, iron shackles
  for (const side of ['l', 'r']) {
    const dir = side === 'l' ? 1 : -1;
    const sh = r.pos(`shoulder_${side}`);
    const ua = r.pos(`upper_arm_${side}`);
    const fa = r.pos(`forearm_${side}`);
    const ha = r.pos(`hand_${side}`);
    const wpS = r.pos(`weapon_${side}`);
    r.limb(`shoulder_${side}`, 'oxblood', sh, ua, 0.088 * s, 0.082 * s, 6);
    r.limb(`upper_arm_${side}`, 'oxblood', ua, fa, 0.084 * s, 0.098 * s, 6);
    r.veil(`upper_arm_${side}`, 'oxblood', addOffset(ua, dir * 0.15 * s, -0.05 * s, 0), 0.15 * s, 0.08 * s, 0.28 * s, 0.04 * s);
    // Elongated bone-grafted forearm & skeletal hand
    r.limb(`forearm_${side}`, 'bone', fa, ha, 0.042 * s, 0.032 * s, 6);
    r.prism(`forearm_${side}`, 'iron', addOffset(ha, -dir * 0.03 * s, 0, 0), 0.048 * s, 0.048 * s, 0.028 * s, 6, [0, 0, Math.PI / 2]);
    r.limb(`hand_${side}`, 'bone', ha, wpS, 0.034 * s, 0.024 * s, 5);
  }

  // Left hand (weapon_l): Tarnished brass sanctuary key-ring with 3 hanging keys (hero_boss.png)
  const wL = r.pos('weapon_l');
  r.prism('weapon_l', 'brass', addOffset(wL, 0, -0.06 * s, 0), 0.058 * s, 0.058 * s, 0.014 * s, 7, [Math.PI / 2, 0, 0]);
  for (let k = -1; k <= 1; k++) {
    const kx = wL[0] + k * 0.034 * s;
    const ky = wL[1] - 0.11 * s;
    r.limb('weapon_l', 'brass', [kx, ky, wL[2]], [kx, ky - 0.15 * s, wL[2]], 0.008 * s, 0.008 * s, 4);
    r.box('weapon_l', 'brass', [kx + 0.016 * s, ky - 0.125 * s, wL[2]], [0.028 * s, 0.036 * s, 0.010 * s]);
  }

  // Right hand (weapon_r): Towering Ossuary Crozier-Spear / Bone Scepter
  const wR = r.pos('weapon_r');
  const staffBot = addOffset(wR, 0, -1.05 * s, 0);
  const staffTop = addOffset(wR, 0, 0.72 * s, 0);
  r.limb('weapon_r', 'wood', staffBot, staffTop, 0.022 * s, 0.025 * s, 6);
  // Oxblood grip wrap & iron butt-spike
  r.prism('weapon_r', 'oxblood', wR, 0.028 * s, 0.028 * s, 0.24 * s, 6);
  r.blade('weapon_r', 'iron', staffBot, addOffset(staffBot, 0, -0.18 * s, 0), 0.040 * s, 0.016 * s);
  // Sculpted vertebrae & femur ossuary finial at top of crozier-spear
  r.loft('weapon_r', 'bone', [
    [staffTop[1] - 0.04 * s, 0.032 * s, 0.032 * s, staffTop[0], staffTop[2]],
    [staffTop[1] + 0.08 * s, 0.062 * s, 0.048 * s, staffTop[0], staffTop[2]],
    [staffTop[1] + 0.22 * s, 0.072 * s, 0.052 * s, staffTop[0], staffTop[2]],
    [staffTop[1] + 0.34 * s, 0.045 * s, 0.036 * s, staffTop[0], staffTop[2]],
  ], 6);
  r.prism('weapon_r', 'brass', addOffset(staffTop, 0, -0.02 * s, 0), 0.044 * s, 0.038 * s, 0.055 * s, 6);
  r.horn('weapon_r', 'bone', addOffset(staffTop, 0, 0.14 * s, 0.03 * s), [0, 0.85, 0.5], 0.24 * s, 0.026 * s, 0.75, 4, 5);
  r.blade('weapon_r', 'brass', addOffset(staffTop, 0, 0.24 * s, 0), addOffset(staffTop, 0, 0.44 * s, 0), 0.052 * s, 0.018 * s);

  return r.build();
}

// ---------------------------------------------------------------------------
// Build & export all 5 Reliquary Penitents
// ---------------------------------------------------------------------------
async function main() {
  const specs = [
    { slug: 'bell_helm_flagellant', build: buildBellHelmFlagellant, anim: { style: 'skirmisher', hunch: 0.18 } },
    { slug: 'thurible_cage_acolyte', build: buildThuribleCageAcolyte, anim: { style: 'ranged', hunch: 0.16 } },
    { slug: 'rib_bolted_halberdier', build: buildRibBoltedHalberdier, anim: { style: 'duelist', hunch: 0.05 } },
    { slug: 'iron_maiden_carrier', build: buildIronMaidenCarrier, anim: { style: 'brute', hunch: 0.12 } },
    { slug: 'ossuary_confessor', build: buildOssuaryConfessor, anim: { style: 'boss', hunch: 0.04 } },
  ];

  const summary = [];
  for (const spec of specs) {
    const built = spec.build();
    const res = await exportEnemyPair(built, OUT_DIR, spec.slug, spec.anim);
    summary.push({
      slug: spec.slug,
      style: spec.anim.style,
      triangles: res.glb.triangles,
      joints: res.glb.joints,
      bounds_m: res.glb.bounds.size.map((v) => Number(v.toFixed(3))),
      glb_bytes: res.glb.bytes,
      md3_bytes: res.md3.bytes,
    });
  }
  console.log(JSON.stringify({ ok: true, count: summary.length, models: summary }, null, 2));
}

main().catch((err) => {
  console.error(err);
  process.exit(1);
});
