#!/usr/bin/env node
// Builds all 5 humanoid PSX/Saturn 3D models (T-pose rigged GLB + 60-frame animated MD3)
// for Alternate Enemy Roster 06: The Vesper Bridegrooms.

import { fileURLToPath } from 'node:url';
import { dirname, join } from 'node:path';
import { createHumanoidRig, exportEnemyPair, MATERIALS } from '../shared/psx_kit.mjs';

const __dirname = dirname(fileURLToPath(import.meta.url));
const OUT_DIR = join(__dirname, 'models');

// Helper: small suture stitches along a vertical segment
function addSutures(r, joint, x, yBot, yTop, z, count = 4, w = 0.024) {
  for (let i = 0; i < count; i++) {
    const t = count === 1 ? 0.5 : i / (count - 1);
    const y = yBot + (yTop - yBot) * t;
    r.box(joint, 'dark', [x, y, z], [w, 0.006, 0.006], [0, 0, (i % 2 === 0 ? 0.14 : -0.14)]);
  }
}

// Helper: ornate sweeping-hilt rapier (held perpendicular/angled down from hand in T-pose)
function addRapier(r, joint, origin, dir, bladeLen = 0.78, scale = 1.0) {
  const [ox, oy, oz] = origin;
  const len = Math.hypot(dir[0], dir[1], dir[2]) || 1;
  const dx = dir[0] / len, dy = dir[1] / len, dz = dir[2] / len;
  const pt = (d) => [ox + dx * d, oy + dy * d, oz + dz * d];

  // Pommel & grip
  r.limb(joint, 'velvet', pt(-0.14 * scale), pt(0.02 * scale), 0.014 * scale, 0.015 * scale, 5);
  r.prism(joint, 'brass', pt(-0.155 * scale), 0.022 * scale, 0.018 * scale, 0.032 * scale, 6);

  // Sweeping cup/basket guard & cross-quillons
  r.prism(joint, 'brass', pt(0.04 * scale), 0.062 * scale, 0.028 * scale, 0.055 * scale, 6, [0, 0, Math.atan2(-dx, dy)]);
  // Cross-guard bar perpendicular to blade
  r.limb(joint, 'brass', [ox - 0.08 * scale, oy + 0.02 * scale, oz + 0.06 * scale], [ox + 0.08 * scale, oy + 0.02 * scale, oz - 0.06 * scale], 0.010 * scale, 0.008 * scale, 4);
  // Knuckle bow
  r.limb(joint, 'brass', pt(-0.13 * scale), [ox + dx * -0.05 * scale, oy + dy * -0.05 * scale, oz + dz * -0.05 * scale + 0.065 * scale], 0.008 * scale, 0.008 * scale, 4);
  r.limb(joint, 'brass', [ox + dx * -0.05 * scale, oy + dy * -0.05 * scale, oz + dz * -0.05 * scale + 0.065 * scale], pt(0.04 * scale), 0.008 * scale, 0.008 * scale, 4);

  // Needle-thin silver-iron faceted blade
  r.blade(joint, 'porcelain', pt(0.05 * scale), pt(0.05 * scale + bladeLen), 0.036 * scale, 0.010 * scale, 0.0, [0.88, 0.90, 0.94]);
}

// ============================================================================
// 1. VEIL-STITCHED MOURNER (Skirmisher, 1.70 m)
// ============================================================================
function buildVeilStitchedMourner() {
  const h = 1.70;
  const r = createHumanoidRig({
    name: 'veil_stitched_mourner',
    height: h,
    legLength: 0.84,
    hipWidth: 0.095,
    shoulderWidth: 0.175,
    shoulderY: 1.35,
    upperArmLength: 0.25,
    forearmLength: 0.24,
    handLength: 0.10,
    torsoHunch: 0.025,
    neckY: 1.43,
    headY: 1.54,
    weakpointParent: 'neck',
    weakpointOffset: [0, 0.01, 0.062],
  });

  const pPelvis = r.pos('pelvis');
  const pSpine = r.pos('spine');
  const pChest = r.pos('chest');
  const pNeck = r.pos('neck');
  const pHead = r.pos('head');

  // --- Gown & Corseted Bodice ---
  // Floor-length desaturated teal damask under-gown
  r.loft('pelvis', 'teal', [
    [0.04, 0.25, 0.19, 0, -0.01],
    [0.34, 0.20, 0.15, 0, 0.0],
    [0.64, 0.15, 0.12, 0, 0.0],
    [pPelvis[1] + 0.03, 0.115, 0.092, 0, 0.0],
  ], 7, false, true);

  // Split frayed oxblood velvet over-skirt (left, right, back panels for negative space)
  for (const sx of [-1, 1]) {
    r.loft('pelvis', 'oxblood', [
      [0.07, 0.09, 0.14, sx * 0.19, -0.02],
      [0.42, 0.08, 0.12, sx * 0.15, -0.01],
      [pPelvis[1] + 0.02, 0.065, 0.09, sx * 0.095, 0.0],
    ], 5, false, true);
    // Jagged hem tatters
    r.blade('pelvis', 'oxblood', [sx * 0.23, 0.16, 0.05], [sx * 0.27, 0.01, 0.06], 0.055, 0.012);
    r.blade('pelvis', 'oxblood', [sx * 0.17, 0.15, -0.09], [sx * 0.20, 0.02, -0.12], 0.055, 0.012);
  }
  // Back over-skirt drape
  r.veil('pelvis', 'oxblood', [0, pPelvis[1] + 0.02, -0.08], 0.22, 0.36, 0.78, 0.06);

  // Hidden slender legs/shoes peeking beneath hem (for walk animation silhouette)
  for (const side of ['l', 'r']) {
    const th = r.pos(`thigh_${side}`);
    const kn = r.pos(`shin_${side}`);
    const ft = r.pos(`foot_${side}`);
    r.limb(`thigh_${side}`, 'velvet', th, kn, 0.056, 0.044, 5);
    r.limb(`shin_${side}`, 'linen', kn, ft, 0.038, 0.030, 5);
    r.box(`foot_${side}`, 'dark', [ft[0], 0.03, ft[2] + 0.04], [0.072, 0.055, 0.17]);
  }

  // Hourglass bodice (oxblood velvet corset over teal damask center stomacher)
  r.loft('spine', 'oxblood', [
    [pSpine[1] - 0.08, 0.105, 0.088, 0, pSpine[2]],
    [pChest[1] - 0.04, 0.128, 0.098, 0, pChest[2]],
  ], 6);
  // Teal damask center bodice panel
  r.box('spine', 'teal', [0, pSpine[1] + 0.02, pSpine[2] + 0.072], [0.085, 0.18, 0.045]);
  // Upper chest & narrow waist
  r.loft('chest', 'oxblood', [
    [pChest[1] - 0.04, 0.125, 0.096, 0, pChest[2]],
    [pChest[1] + 0.11, 0.165, 0.108, 0, pChest[2]],
    [pNeck[1] - 0.01, 0.088, 0.078, 0, pNeck[2]],
  ], 6);

  // Jagged mourning mantle / shawl over shoulders with burial-lace trim
  r.loft('chest', 'oxblood', [
    [pChest[1] - 0.02, 0.23, 0.15, 0, pChest[2] - 0.01],
    [pChest[1] + 0.12, 0.19, 0.125, 0, pChest[2]],
    [pNeck[1] + 0.01, 0.095, 0.088, 0, pNeck[2]],
  ], 7, false, true);
  // Pale tattered burial-lace collar ruffle
  r.loft('chest', 'linen', [
    [pChest[1] + 0.05, 0.165, 0.125, 0, pChest[2] + 0.015],
    [pNeck[1] - 0.01, 0.105, 0.092, 0, pNeck[2] + 0.01],
  ], 6, false, true);
  // Hanging mantle tatters
  for (const sx of [-1, 1]) {
    r.blade('chest', 'oxblood', [sx * 0.19, pChest[1] + 0.04, pChest[2] + 0.04], [sx * 0.22, pChest[1] - 0.16, pChest[2] + 0.06], 0.06, 0.012);
    r.blade('chest', 'linen', [sx * 0.12, pChest[1] + 0.07, pChest[2] + 0.09], [sx * 0.13, pChest[1] - 0.05, pChest[2] + 0.10], 0.045, 0.01);
  }

  // --- Sutured Throat (Weakpoint) & Porcelain Masked Head + Hood ---
  r.limb('neck', 'porcelain', [pNeck[0], pNeck[1] - 0.02, pNeck[2]], [pHead[0], pHead[1] - 0.05, pHead[2]], 0.046, 0.042, 6);
  // Exposed sutured throat seam on weakpoint joint
  r.box('weakpoint', 'tissue', r.pos('weakpoint'), [0.022, 0.085, 0.016]);
  addSutures(r, 'weakpoint', 0, r.pos('weakpoint')[1] - 0.036, r.pos('weakpoint')[1] + 0.036, r.pos('weakpoint')[2] + 0.008, 4, 0.034);

  // Cracked porcelain oval head/mask
  r.loft('head', 'porcelain', [
    [pHead[1] - 0.08, 0.058, 0.070, pHead[0], pHead[2] + 0.005],
    [pHead[1] + 0.01, 0.078, 0.092, pHead[0], pHead[2] + 0.008],
    [pHead[1] + 0.10, 0.074, 0.086, pHead[0], pHead[2]],
    [pHead[1] + 0.15, 0.040, 0.048, pHead[0], pHead[2] - 0.005],
  ], 6);

  // Stitched burial-lace veil band across upper face (eyes obscured by taut gauze + vertical seam)
  r.box('head', 'linen', [pHead[0], pHead[1] + 0.022, pHead[2] + 0.084], [0.115, 0.095, 0.024]);
  // Vertical stitch seam & hairline porcelain crack down mask
  r.box('head', 'dark', [pHead[0], pHead[1] + 0.018, pHead[2] + 0.098], [0.007, 0.115, 0.007]);
  addSutures(r, 'head', pHead[0], pHead[1] - 0.02, pHead[1] + 0.055, pHead[2] + 0.098, 4, 0.022);
  // Subtle dark parted lips below veil
  r.box('head', 'dark', [pHead[0], pHead[1] - 0.042, pHead[2] + 0.082], [0.036, 0.012, 0.012]);

  // Close-fitting oxblood velvet mourning hood framing the mask
  r.loft('head', 'oxblood', [
    [pHead[1] - 0.10, 0.098, 0.105, pHead[0], pHead[2] - 0.022],
    [pHead[1] + 0.02, 0.110, 0.112, pHead[0], pHead[2] - 0.025],
    [pHead[1] + 0.13, 0.098, 0.105, pHead[0], pHead[2] - 0.020],
    [pHead[1] + 0.185, 0.052, 0.062, pHead[0], pHead[2] - 0.018],
  ], 6, false, true);
  // Billowing trailing burial-lace veil behind hood/back
  r.veil('head', 'velvet', [pHead[0], pHead[1] + 0.08, pHead[2] - 0.10], 0.16, 0.34, 0.85, 0.05);
  r.ribbon('chest', 'linen', [
    [0, pNeck[1], pNeck[2] - 0.10],
    [0.05, pSpine[1], pSpine[2] - 0.15],
    [0.08, 0.45, -0.18],
  ], 0.065, 0.012);
  r.ribbon('chest', 'linen', [
    [0, pNeck[1], pNeck[2] - 0.10],
    [-0.06, pSpine[1] - 0.04, pSpine[2] - 0.14],
    [-0.09, 0.42, -0.17],
  ], 0.055, 0.012);

  // --- Arms & Twin Slender Brass Stiletto Bodkins ---
  for (const side of ['l', 'r']) {
    const sh = r.pos(`shoulder_${side}`);
    const ua = r.pos(`upper_arm_${side}`);
    const fa = r.pos(`forearm_${side}`);
    const ha = r.pos(`hand_${side}`);
    const wp = r.pos(`weapon_${side}`);

    r.limb(`shoulder_${side}`, 'oxblood', sh, ua, 0.058, 0.050, 6);
    r.limb(`upper_arm_${side}`, 'oxblood', ua, fa, 0.048, 0.038, 6);
    // Hanging frayed oxblood sleeve tatter at elbow
    r.blade(`upper_arm_${side}`, 'oxblood', [fa[0], fa[1] - 0.02, fa[2]], [fa[0], fa[1] - 0.24, fa[2] - 0.03], 0.06, 0.012);
    // Fitted teal damask forearm sleeve
    r.limb(`forearm_${side}`, 'teal', fa, ha, 0.038, 0.028, 6);
    // Pale porcelain hand
    r.limb(`hand_${side}`, 'porcelain', ha, wp, 0.026, 0.018, 5);
  }

  // Primary slender brass stiletto in right hand (angled down-forward)
  const wr = r.pos('weapon_r');
  r.prism('weapon_r', 'brass', wr, 0.016, 0.016, 0.10, 5, [0.25, 0, 0.15]);
  r.box('weapon_r', 'brass', [wr[0], wr[1] - 0.04, wr[2] + 0.01], [0.095, 0.014, 0.018]);
  r.blade('weapon_r', 'brass', [wr[0], wr[1] - 0.04, wr[2] + 0.01], [wr[0] - 0.08, wr[1] - 0.62, wr[2] + 0.16], 0.028, 0.010);

  // Secondary reverse-grip slender brass bodkin in left hand
  const wl = r.pos('weapon_l');
  r.prism('weapon_l', 'brass', wl, 0.014, 0.014, 0.08, 5);
  r.box('weapon_l', 'brass', [wl[0], wl[1] - 0.03, wl[2] + 0.01], [0.075, 0.012, 0.016]);
  r.blade('weapon_l', 'brass', [wl[0], wl[1] - 0.03, wl[2] + 0.01], [wl[0] + 0.05, wr[1] - 0.44, wl[2] + 0.12], 0.024, 0.009);

  return r.build();
}

// ============================================================================
// 2. CANDELABRA-NEEDLE VALET (Ranged, 1.90 m)
// ============================================================================
function buildCandelabraNeedleValet() {
  const h = 1.90;
  const r = createHumanoidRig({
    name: 'candelabra_needle_valet',
    height: h,
    legLength: 0.94,
    hipWidth: 0.10,
    shoulderWidth: 0.20,
    shoulderY: 1.50,
    upperArmLength: 0.29,
    forearmLength: 0.27,
    handLength: 0.10,
    torsoHunch: 0.035,
    neckY: 1.59,
    headY: 1.72,
    weakpointParent: 'chest',
    weakpointOffset: [0, -0.01, 0.125],
  });

  const pPelvis = r.pos('pelvis');
  const pSpine = r.pos('spine');
  const pChest = r.pos('chest');
  const pNeck = r.pos('neck');
  const pHead = r.pos('head');

  // --- Aristocratic Breeches, Stockings & Buckled Shoes ---
  r.loft('pelvis', 'dark', [
    [pPelvis[1] - 0.08, 0.14, 0.105, 0, 0],
    [pPelvis[1] + 0.08, 0.135, 0.10, 0, 0],
  ], 6);

  for (const side of ['l', 'r']) {
    const th = r.pos(`thigh_${side}`);
    const kn = r.pos(`shin_${side}`);
    const ft = r.pos(`foot_${side}`);
    r.limb(`thigh_${side}`, 'dark', th, kn, 0.075, 0.054, 6);
    // Knee garter & pale linen stocking
    r.prism(`shin_${side}`, 'brass', [kn[0], kn[1] - 0.01, kn[2]], 0.054, 0.054, 0.025, 6);
    r.limb(`shin_${side}`, 'linen', kn, ft, 0.046, 0.034, 6);
    // Buckled dark aristocratic shoe
    r.box(`foot_${side}`, 'dark', [ft[0], 0.035, ft[2] + 0.045], [0.082, 0.065, 0.21]);
    r.box(`foot_${side}`, 'brass', [ft[0], 0.068, ft[2] + 0.085], [0.045, 0.018, 0.032]);
  }

  // --- Damask Waistcoat & Frayed Oxblood Tailcoat ---
  // Teal-brass damask inner waistcoat
  r.loft('spine', 'teal', [
    [pSpine[1] - 0.10, 0.122, 0.095, 0, pSpine[2]],
    [pChest[1] - 0.04, 0.145, 0.112, 0, pChest[2]],
  ], 6);
  r.loft('chest', 'teal', [
    [pChest[1] - 0.04, 0.145, 0.112, 0, pChest[2]],
    [pChest[1] + 0.14, 0.185, 0.122, 0, pChest[2]],
    [pNeck[1], 0.095, 0.082, 0, pNeck[2]],
  ], 6);
  // Brass corsetry stays & waistcoat ribs
  for (let i = 0; i < 4; i++) {
    const y = pSpine[1] - 0.04 + i * 0.065;
    r.box('spine', 'brass', [0, y, pSpine[2] + 0.102], [0.11, 0.014, 0.018]);
  }
  // Weakpoint: Exposed ornate brass corsetry clasp at solar plexus
  const wp = r.pos('weakpoint');
  r.prism('weakpoint', 'brass', wp, 0.048, 0.042, 0.028, 6, [Math.PI / 2, 0, 0]);
  r.prism('weakpoint', 'ember', [wp[0], wp[1], wp[2] + 0.012], 0.024, 0.020, 0.018, 6, [Math.PI / 2, 0, 0]);

  // Open oxblood velvet tailcoat (side fronts, lapels, high collar, split tails)
  for (const sx of [-1, 1]) {
    // Coat front flank
    r.box('chest', 'oxblood', [sx * 0.12, pChest[1] + 0.04, pChest[2] + 0.03], [0.11, 0.30, 0.17]);
    // Wide flared lapel
    r.box('chest', 'brass', [sx * 0.095, pChest[1] + 0.08, pChest[2] + 0.118], [0.055, 0.18, 0.022], [0, sx * -0.22, sx * 0.18]);
    // Flared oxblood coat-tail
    r.loft('pelvis', 'oxblood', [
      [pPelvis[1] - 0.42, 0.085, 0.105, sx * 0.14, -0.04],
      [pPelvis[1] + 0.04, 0.075, 0.095, sx * 0.11, -0.01],
    ], 5, false, true);
  }
  // Coat back
  r.veil('pelvis', 'oxblood', [0, pChest[1] + 0.12, pChest[2] - 0.11], 0.28, 0.34, 0.96, 0.05);

  // Subtle brass candelabra shoulder-rack collar behind upper shoulders (echoing ROSTER.md)
  r.limb('chest', 'brass', [-0.24, pNeck[1] + 0.02, pNeck[2] - 0.09], [0.24, pNeck[1] + 0.02, pNeck[2] - 0.09], 0.016, 0.016, 5);
  for (const sx of [-0.22, -0.12, 0.12, 0.22]) {
    r.limb('chest', 'iron', [sx, pNeck[1] + 0.02, pNeck[2] - 0.09], [sx * 1.15, pNeck[1] + 0.22, pNeck[2] - 0.11], 0.008, 0.003, 4);
  }

  // --- High Cravat, Gaunt Aristocrat Head & Swept Hair ---
  r.prism('neck', 'linen', [pNeck[0], pNeck[1] + 0.02, pNeck[2] + 0.01], 0.068, 0.058, 0.10, 6);
  // Gaunt porcelain head
  r.loft('head', 'porcelain', [
    [pHead[1] - 0.085, 0.056, 0.072, pHead[0], pHead[2] + 0.01],
    [pHead[1] + 0.01, 0.078, 0.095, pHead[0], pHead[2] + 0.01],
    [pHead[1] + 0.10, 0.080, 0.095, pHead[0], pHead[2]],
    [pHead[1] + 0.155, 0.050, 0.060, pHead[0], pHead[2] - 0.01],
  ], 6);
  // Swept-back pale aristocratic hair
  r.loft('head', 'linen', [
    [pHead[1] - 0.02, 0.088, 0.088, pHead[0], pHead[2] - 0.025],
    [pHead[1] + 0.11, 0.092, 0.095, pHead[0], pHead[2] - 0.022],
    [pHead[1] + 0.165, 0.058, 0.068, pHead[0], pHead[2] - 0.015],
  ], 6);
  // Sunken dark eyes & brow shadow
  r.box('head', 'dark', [pHead[0] - 0.028, pHead[1] + 0.025, pHead[2] + 0.088], [0.026, 0.016, 0.016]);
  r.box('head', 'dark', [pHead[0] + 0.028, pHead[1] + 0.025, pHead[2] + 0.088], [0.026, 0.016, 0.016]);
  r.box('head', 'dark', [pHead[0], pHead[1] - 0.036, pHead[2] + 0.082], [0.034, 0.010, 0.010]);

  // --- Arms ---
  for (const side of ['l', 'r']) {
    const sh = r.pos(`shoulder_${side}`);
    const ua = r.pos(`upper_arm_${side}`);
    const fa = r.pos(`forearm_${side}`);
    const ha = r.pos(`hand_${side}`);
    const wpPos = r.pos(`weapon_${side}`);

    r.limb(`shoulder_${side}`, 'oxblood', sh, ua, 0.068, 0.058, 6);
    r.limb(`upper_arm_${side}`, 'oxblood', ua, fa, 0.055, 0.044, 6);
    r.limb(`forearm_${side}`, 'oxblood', fa, ha, 0.045, 0.042, 6);
    // Ornate brass-trimmed cuff + lace ruffle
    r.prism(`forearm_${side}`, 'brass', [ha[0] + (side === 'l' ? -0.025 : 0.025), ha[1], ha[2]], 0.046, 0.048, 0.045, 6, [0, 0, Math.PI / 2]);
    r.prism(`hand_${side}`, 'linen', ha, 0.038, 0.042, 0.025, 6, [0, 0, Math.PI / 2]);
    r.limb(`hand_${side}`, 'porcelain', ha, wpPos, 0.030, 0.022, 5);
  }

  // --- Signature Weapon (Right): Silver-Brass Candelabra Needle-Fan Emitter ---
  const wr = r.pos('weapon_r');
  // Curved brass fan hub
  r.prism('weapon_r', 'brass', [wr[0], wr[1] + 0.04, wr[2] + 0.02], 0.038, 0.058, 0.06, 6);
  // 7 radiating silver-brass needle-fan pins fanning upward & slightly forward
  const fanAngles = [-0.95, -0.62, -0.30, 0.0, 0.30, 0.62, 0.95];
  for (let i = 0; i < fanAngles.length; i++) {
    const a = fanAngles[i];
    const len = i === 3 ? 0.44 : (i % 2 === 1 ? 0.38 : 0.34);
    const tip = [
      wr[0] + Math.sin(a) * len * 0.45,
      wr[1] + 0.05 + Math.cos(a) * len,
      wr[2] + 0.02 + Math.abs(Math.sin(a)) * 0.06 + 0.04,
    ];
    r.limb('weapon_r', i === 3 ? 'brass' : 'iron', [wr[0], wr[1] + 0.05, wr[2] + 0.02], tip, 0.008, 0.003, 4);
    // Wax tapers + ember candle flames on the 4 upper candelabra prongs
    if (i >= 1 && i <= 5 && i !== 2 && i !== 4 || i === 3) {
      const cBase = [
        wr[0] + Math.sin(a) * (len * 0.72) * 0.45,
        wr[1] + 0.05 + Math.cos(a) * (len * 0.72),
        wr[2] + 0.05,
      ];
      r.prism('weapon_r', 'brass', cBase, 0.016, 0.020, 0.018, 5);
      r.prism('weapon_r', 'wax', [cBase[0], cBase[1] + 0.05, cBase[2]], 0.011, 0.009, 0.09, 5);
      r.prism('weapon_r', 'ember', [cBase[0], cBase[1] + 0.115, cBase[2]], 0.012, 0.002, 0.045, 5);
    }
  }

  // --- Left Hand: Upright Brass Candlestick with Glowing Taper ---
  const wl = r.pos('weapon_l');
  r.prism('weapon_l', 'brass', [wl[0], wl[1] + 0.03, wl[2] + 0.02], 0.034, 0.020, 0.035, 6);
  r.prism('weapon_l', 'wax', [wl[0], wl[1] + 0.11, wl[2] + 0.02], 0.014, 0.012, 0.14, 5);
  r.prism('weapon_l', 'ember', [wl[0], wl[1] + 0.205, wl[2] + 0.02], 0.015, 0.002, 0.055, 5);

  return r.build();
}

// ============================================================================
// 3. SPLIT-CLAVICLE FENCER (Duelist, 2.05 m)
// ============================================================================
function buildSplitClavicleFencer() {
  const h = 2.05;
  const r = createHumanoidRig({
    name: 'split_clavicle_fencer',
    height: h,
    legLength: 1.02,
    hipWidth: 0.105,
    shoulderWidth: 0.215,
    shoulderY: 1.62,
    upperArmLength: 0.31,
    forearmLength: 0.29,
    handLength: 0.105,
    torsoHunch: 0.01,
    neckY: 1.72,
    headY: 1.86,
    weakpointParent: 'chest',
    weakpointOffset: [0, 0.05, 0.12],
    // Extra pale articulated third arm emerging from beneath the left velvet sleeve
    extraJoints: [
      { name: 'extra_upper_arm', parent: 'upper_arm_l', offset: [0.18, -0.05, 0.03], role: 'extra_arm' },
      { name: 'extra_forearm', parent: 'extra_upper_arm', offset: [0.11, -0.22, 0.05], role: 'extra_arm' },
      { name: 'extra_hand', parent: 'extra_forearm', offset: [0.06, -0.18, 0.04], role: 'extra_arm' },
    ],
  });

  const pPelvis = r.pos('pelvis');
  const pSpine = r.pos('spine');
  const pChest = r.pos('chest');
  const pNeck = r.pos('neck');
  const pHead = r.pos('head');

  // --- Breeches, Pale Stockings & Buckled Shoes ---
  r.loft('pelvis', 'dark', [
    [pPelvis[1] - 0.08, 0.145, 0.11, 0, 0],
    [pPelvis[1] + 0.08, 0.135, 0.10, 0, 0],
  ], 6);
  for (const side of ['l', 'r']) {
    const th = r.pos(`thigh_${side}`);
    const kn = r.pos(`shin_${side}`);
    const ft = r.pos(`foot_${side}`);
    r.limb(`thigh_${side}`, 'dark', th, kn, 0.076, 0.054, 6);
    r.limb(`shin_${side}`, 'linen', kn, ft, 0.046, 0.035, 6);
    r.box(`foot_${side}`, 'dark', [ft[0], 0.036, ft[2] + 0.048], [0.084, 0.066, 0.22]);
    r.box(`foot_${side}`, 'brass', [ft[0], 0.070, ft[2] + 0.09], [0.046, 0.018, 0.034]);
  }

  // --- Teal Damask Waistcoat & Open Split-Clavicle Collar ---
  r.loft('spine', 'teal', [
    [pSpine[1] - 0.10, 0.125, 0.095, 0, pSpine[2]],
    [pChest[1] - 0.04, 0.148, 0.112, 0, pChest[2]],
  ], 6);
  // Upper chest: pale porcelain exposed sternum beneath open shirt collar
  r.loft('chest', 'porcelain', [
    [pChest[1] - 0.04, 0.145, 0.110, 0, pChest[2]],
    [pChest[1] + 0.15, 0.185, 0.118, 0, pChest[2]],
    [pNeck[1], 0.090, 0.078, 0, pNeck[2]],
  ], 6);

  // Split-Clavicle Weakpoint: vertical surgical gash, cross-sutures & brass hooks
  const wp = r.pos('weakpoint');
  r.box('weakpoint', 'tissue', [wp[0], wp[1] + 0.02, wp[2] - 0.005], [0.028, 0.16, 0.024]);
  addSutures(r, 'weakpoint', wp[0], wp[1] - 0.05, wp[1] + 0.09, wp[2] + 0.010, 6, 0.042);
  for (const sx of [-1, 1]) {
    r.box('weakpoint', 'brass', [sx * 0.028, wp[1] + 0.03, wp[2] + 0.008], [0.016, 0.018, 0.014]);
    r.box('weakpoint', 'brass', [sx * 0.026, wp[1] - 0.03, wp[2] + 0.008], [0.016, 0.018, 0.014]);
  }

  // Wide flared open linen shirt collar framing the split clavicle
  for (const sx of [-1, 1]) {
    r.box('chest', 'linen', [sx * 0.088, pNeck[1] - 0.01, pNeck[2] + 0.055], [0.082, 0.095, 0.024], [0.22, sx * -0.45, sx * -0.25]);
  }

  // Frayed oxblood velvet fencing coat
  for (const sx of [-1, 1]) {
    r.box('chest', 'oxblood', [sx * 0.135, pChest[1] + 0.04, pChest[2] + 0.02], [0.115, 0.34, 0.185]);
    // Split ragged coat tails
    r.loft('pelvis', 'oxblood', [
      [pPelvis[1] - 0.48, 0.09, 0.11, sx * 0.15, -0.04],
      [pPelvis[1] + 0.04, 0.075, 0.095, sx * 0.115, -0.01],
    ], 5, false, true);
    r.blade('pelvis', 'oxblood', [sx * 0.16, pPelvis[1] - 0.44, 0.02], [sx * 0.19, pPelvis[1] - 0.58, 0.03], 0.05, 0.012);
  }
  r.veil('pelvis', 'oxblood', [0, pChest[1] + 0.15, pChest[2] - 0.11], 0.30, 0.36, 1.05, 0.05);

  // --- Aristocratic Head & Powdered Hair ---
  r.limb('neck', 'porcelain', [pNeck[0], pNeck[1] - 0.02, pNeck[2]], [pHead[0], pHead[1] - 0.05, pHead[2]], 0.050, 0.046, 6);
  r.box('neck', 'tissue', [pNeck[0], pNeck[1] + 0.03, pNeck[2] + 0.044], [0.016, 0.09, 0.012]);
  addSutures(r, 'neck', pNeck[0], pNeck[1] - 0.01, pNeck[1] + 0.06, pNeck[2] + 0.052, 4, 0.026);

  r.loft('head', 'porcelain', [
    [pHead[1] - 0.088, 0.058, 0.074, pHead[0], pHead[2] + 0.01],
    [pHead[1] + 0.01, 0.080, 0.096, pHead[0], pHead[2] + 0.01],
    [pHead[1] + 0.105, 0.082, 0.096, pHead[0], pHead[2]],
    [pHead[1] + 0.16, 0.050, 0.062, pHead[0], pHead[2] - 0.01],
  ], 6);
  // Swept powdered hair + nape ribbon
  r.loft('head', 'linen', [
    [pHead[1] - 0.01, 0.092, 0.094, pHead[0], pHead[2] - 0.022],
    [pHead[1] + 0.11, 0.098, 0.100, pHead[0], pHead[2] - 0.020],
    [pHead[1] + 0.172, 0.062, 0.072, pHead[0], pHead[2] - 0.012],
  ], 6);
  r.box('head', 'dark', [pHead[0], pHead[1] - 0.07, pHead[2] - 0.075], [0.06, 0.035, 0.03]);
  // Eyes & cheek crack
  r.box('head', 'dark', [pHead[0] - 0.028, pHead[1] + 0.025, pHead[2] + 0.090], [0.025, 0.014, 0.014]);
  r.box('head', 'dark', [pHead[0] + 0.028, pHead[1] + 0.025, pHead[2] + 0.090], [0.025, 0.014, 0.014]);
  r.box('head', 'dark', [pHead[0] - 0.032, pHead[1] - 0.010, pHead[2] + 0.088], [0.006, 0.048, 0.008], [0, 0, 0.25]);

  // --- Main Arms ---
  for (const side of ['l', 'r']) {
    const sh = r.pos(`shoulder_${side}`);
    const ua = r.pos(`upper_arm_${side}`);
    const fa = r.pos(`forearm_${side}`);
    const ha = r.pos(`hand_${side}`);
    const wpPos = r.pos(`weapon_${side}`);

    r.limb(`shoulder_${side}`, 'oxblood', sh, ua, 0.070, 0.060, 6);
    r.limb(`upper_arm_${side}`, 'oxblood', ua, fa, 0.056, 0.044, 6);
    // Torn velvet sleeve tatters at elbow
    r.blade(`upper_arm_${side}`, 'oxblood', [fa[0], fa[1] - 0.02, fa[2]], [fa[0], fa[1] - 0.18, fa[2] - 0.02], 0.052, 0.012);
    r.limb(`forearm_${side}`, 'oxblood', fa, ha, 0.046, 0.044, 6);
    // Turned-back brass-trimmed cuff & linen lace ruffle
    r.prism(`forearm_${side}`, 'brass', [ha[0] + (side === 'l' ? -0.03 : 0.03), ha[1], ha[2]], 0.050, 0.054, 0.06, 6, [0, 0, Math.PI / 2]);
    r.prism(`hand_${side}`, 'linen', ha, 0.040, 0.044, 0.028, 6, [0, 0, Math.PI / 2]);
    r.limb(`hand_${side}`, 'porcelain', ha, wpPos, 0.032, 0.024, 5);
  }

  // --- Extra Pale Articulated Third Arm (via extraJoints!) ---
  const eua = r.pos('extra_upper_arm');
  const efa = r.pos('extra_forearm');
  const eha = r.pos('extra_hand');
  // Torn dark-oxblood sleeve opening where the third arm emerges
  r.prism('extra_upper_arm', 'oxblood', [eua[0] - 0.02, eua[1] + 0.03, eua[2]], 0.042, 0.048, 0.06, 5);
  r.limb('extra_upper_arm', 'porcelain', eua, efa, 0.032, 0.024, 5);
  r.limb('extra_forearm', 'porcelain', efa, eha, 0.024, 0.018, 5);
  // Crimson suture ring at the extra wrist
  r.prism('extra_hand', 'tissue', eha, 0.022, 0.022, 0.018, 5);
  // Spindly articulated pale fingers reaching downward
  r.limb('extra_hand', 'porcelain', eha, [eha[0] + 0.02, eha[1] - 0.095, eha[2] + 0.02], 0.014, 0.006, 4);
  r.limb('extra_hand', 'porcelain', eha, [eha[0] + 0.05, eha[1] - 0.085, eha[2] + 0.005], 0.012, 0.005, 4);
  r.limb('extra_hand', 'porcelain', eha, [eha[0] - 0.015, eha[1] - 0.075, eha[2] + 0.035], 0.011, 0.005, 4);

  // --- Sweeping-Hilt Silver-Brass Rapier on Right Hand ---
  const wr = r.pos('weapon_r');
  addRapier(r, 'weapon_r', wr, [-0.14, -0.92, 0.28], 0.84, 1.0);

  return r.build();
}

// ============================================================================
// 4. COFFIN-LINTEL PALLBEARER (Brute, 2.25 m)
// ============================================================================
function buildCoffinLintelPallbearer() {
  const h = 2.25;
  const r = createHumanoidRig({
    name: 'coffin_lintel_pallbearer',
    height: h,
    legLength: 1.00,
    hipWidth: 0.165,
    shoulderWidth: 0.33,
    shoulderY: 1.72,
    upperArmLength: 0.32,
    forearmLength: 0.30,
    handLength: 0.12,
    torsoHunch: 0.07,
    neckY: 1.84,
    headY: 1.98,
    weakpointParent: 'neck',
    weakpointOffset: [0, 0.02, 0.10],
  });

  const pPelvis = r.pos('pelvis');
  const pSpine = r.pos('spine');
  const pChest = r.pos('chest');
  const pNeck = r.pos('neck');
  const pHead = r.pos('head');

  // --- Heavy Bandaged Legs & Massive Stance ---
  r.loft('pelvis', 'oxblood', [
    [pPelvis[1] - 0.12, 0.25, 0.19, 0, 0],
    [pPelvis[1] + 0.10, 0.24, 0.18, 0, 0],
  ], 6);

  for (const side of ['l', 'r']) {
    const th = r.pos(`thigh_${side}`);
    const kn = r.pos(`shin_${side}`);
    const ft = r.pos(`foot_${side}`);
    r.limb(`thigh_${side}`, 'dark', th, kn, 0.125, 0.098, 6);
    // Thick linen funeral wrappings on shins
    r.limb(`shin_${side}`, 'linen', kn, ft, 0.095, 0.078, 6);
    r.prism(`shin_${side}`, 'hide', [kn[0], (kn[1] + ft[1]) * 0.5, kn[2]], 0.094, 0.090, 0.06, 6);
    r.box(`foot_${side}`, 'linen', [ft[0], 0.055, ft[2] + 0.055], [0.145, 0.10, 0.27]);
  }

  // Heavy split oxblood pall-coat skirts + tattered linen center tabard
  for (const sx of [-1, 1]) {
    r.loft('pelvis', 'oxblood', [
      [0.36, 0.14, 0.17, sx * 0.22, -0.02],
      [pPelvis[1] + 0.04, 0.13, 0.15, sx * 0.18, 0],
    ], 5, false, true);
  }
  r.veil('pelvis', 'linen', [0, pPelvis[1] + 0.02, 0.16], 0.20, 0.24, 0.58, 0.04);
  r.veil('pelvis', 'oxblood', [0, pPelvis[1] + 0.05, -0.16], 0.42, 0.52, 0.72, 0.06);

  // --- Hulking Barrel Torso, Shroud Sashes & Brass Harness Belts ---
  r.loft('spine', 'linen', [
    [pSpine[1] - 0.14, 0.23, 0.18, 0, pSpine[2]],
    [pChest[1] - 0.05, 0.27, 0.20, 0, pChest[2]],
  ], 6);
  r.loft('chest', 'oxblood', [
    [pChest[1] - 0.06, 0.27, 0.20, 0, pChest[2]],
    [pChest[1] + 0.22, 0.34, 0.22, 0, pChest[2]],
    [pNeck[1], 0.16, 0.14, 0, pNeck[2]],
  ], 6);

  // Broad linen burial shroud cross-sash & leather/brass harness belts
  r.box('spine', 'hide', [0, pSpine[1] - 0.02, pSpine[2] + 0.02], [0.49, 0.075, 0.38]);
  r.box('spine', 'brass', [0, pSpine[1] - 0.02, pSpine[2] + 0.215], [0.095, 0.085, 0.03]);
  // Diagonal harness straps
  r.limb('chest', 'hide', [-0.26, pChest[1] + 0.18, pChest[2] + 0.16], [0.24, pSpine[1] - 0.02, pSpine[2] + 0.17], 0.032, 0.032, 4);
  r.limb('chest', 'hide', [0.26, pChest[1] + 0.18, pChest[2] + 0.16], [-0.24, pSpine[1] - 0.02, pSpine[2] + 0.17], 0.032, 0.032, 4);
  r.prism('chest', 'brass', [0, pChest[1] + 0.06, pChest[2] + 0.21], 0.052, 0.052, 0.026, 6, [Math.PI / 2, 0, 0]);
  // Hanging linen shroud shoulder drape
  r.veil('chest', 'linen', [0.16, pChest[1] + 0.20, pChest[2] + 0.16], 0.14, 0.18, 0.34, 0.04);

  // --- Thick Swollen Neck (Weakpoint) & Bandaged Death-Mask Head ---
  r.prism('neck', 'linen', [pNeck[0], pNeck[1] + 0.02, pNeck[2]], 0.125, 0.115, 0.14, 6);
  // Weakpoint: bolted neck-suture & brass harness collar
  const wp = r.pos('weakpoint');
  r.box('weakpoint', 'tissue', wp, [0.08, 0.05, 0.03]);
  r.box('weakpoint', 'brass', [wp[0] - 0.05, wp[1], wp[2] + 0.008], [0.025, 0.025, 0.02]);
  r.box('weakpoint', 'brass', [wp[0] + 0.05, wp[1], wp[2] + 0.008], [0.025, 0.025, 0.02]);

  // Bandaged head with grim scarred porcelain/hide mask
  r.loft('head', 'linen', [
    [pHead[1] - 0.10, 0.105, 0.115, pHead[0], pHead[2]],
    [pHead[1] + 0.02, 0.120, 0.130, pHead[0], pHead[2]],
    [pHead[1] + 0.13, 0.112, 0.122, pHead[0], pHead[2]],
    [pHead[1] + 0.19, 0.072, 0.080, pHead[0], pHead[2]],
  ], 6);
  // Exposed scarred face plate
  r.box('head', 'porcelain', [pHead[0], pHead[1] + 0.005, pHead[2] + 0.095], [0.135, 0.145, 0.055], [0, 0, 0], [0.85, 0.80, 0.78]);
  r.box('head', 'dark', [pHead[0] - 0.036, pHead[1] + 0.030, pHead[2] + 0.124], [0.032, 0.018, 0.014]);
  r.box('head', 'dark', [pHead[0] + 0.036, pHead[1] + 0.030, pHead[2] + 0.124], [0.032, 0.018, 0.014]);
  r.box('head', 'tissue', [pHead[0] + 0.028, pHead[1] + 0.012, pHead[2] + 0.126], [0.045, 0.012, 0.010], [0, 0, -0.35]);
  r.box('head', 'dark', [pHead[0], pHead[1] - 0.036, pHead[2] + 0.122], [0.052, 0.016, 0.014]);

  // --- Massive Corded Arms ---
  for (const side of ['l', 'r']) {
    const sh = r.pos(`shoulder_${side}`);
    const ua = r.pos(`upper_arm_${side}`);
    const fa = r.pos(`forearm_${side}`);
    const ha = r.pos(`hand_${side}`);
    const wpPos = r.pos(`weapon_${side}`);

    r.limb(`shoulder_${side}`, 'oxblood', sh, ua, 0.125, 0.115, 6);
    r.limb(`upper_arm_${side}`, 'oxblood', ua, fa, 0.105, 0.088, 6);
    // Brass & leather arm-band
    r.prism(`upper_arm_${side}`, 'brass', [(ua[0] + fa[0]) * 0.5, ua[1], ua[2]], 0.102, 0.102, 0.05, 6, [0, 0, Math.PI / 2]);
    // Linen-wrapped heavy forearms
    r.limb(`forearm_${side}`, 'linen', fa, ha, 0.084, 0.068, 6);
    // Huge bandaged fists
    r.box(`hand_${side}`, 'linen', [(ha[0] + wpPos[0]) * 0.5, ha[1], ha[2]], [0.13, 0.105, 0.115]);
  }

  // --- Signature Silhouette: Massive Carved Stone-and-Brass Ossuary Coffin Lintel ---
  // Shouldered horizontally across right shoulder & upper back (matching lineup.png)
  // Attached to shoulder_r so it rides his colossal shoulder cleanly without blowing out contact-sheet width
  const lintelCenter = [-0.08, pHead[1] + 0.12, pChest[2] - 0.08];
  const lintelRot = [0.06, 0.08, -0.14];
  // Main carved stone/timber coffin-lintel monolith (1.18 m long, 0.34 m tall, 0.30 m deep)
  r.box('shoulder_r', 'wood', lintelCenter, [1.18, 0.32, 0.28], lintelRot, [0.82, 0.80, 0.72]);
  // Stepped carved stone cornice cap & base molding
  r.box('shoulder_r', 'bone', [lintelCenter[0], lintelCenter[1] + 0.18, lintelCenter[2]], [1.24, 0.07, 0.34], lintelRot, [0.74, 0.72, 0.66]);
  r.box('shoulder_r', 'bone', [lintelCenter[0], lintelCenter[1] - 0.18, lintelCenter[2]], [1.22, 0.065, 0.33], lintelRot, [0.70, 0.68, 0.62]);
  // Ornate brass relief bands & iron corner braces along the lintel
  for (const bx of [-0.54, -0.18, 0.18, 0.54]) {
    const dy = bx * Math.sin(-0.14);
    r.box('shoulder_r', 'brass', [lintelCenter[0] + bx, lintelCenter[1] + dy, lintelCenter[2]], [0.055, 0.36, 0.32], lintelRot);
  }
  // Carved front brass funerary relief medallion on lintel face
  r.box('shoulder_r', 'brass', [lintelCenter[0] - 0.28, lintelCenter[1] + 0.04, lintelCenter[2] + 0.155], [0.22, 0.16, 0.03], lintelRot);
  r.box('shoulder_r', 'brass', [lintelCenter[0] + 0.28, lintelCenter[1] - 0.04, lintelCenter[2] + 0.155], [0.22, 0.16, 0.03], lintelRot);

  // Heavy iron funeral chain & brass pall-ring held in right hand (weapon_r)
  const wr = r.pos('weapon_r');
  r.prism('weapon_r', 'iron', [wr[0], wr[1] - 0.06, wr[2]], 0.055, 0.055, 0.03, 6, [Math.PI / 2, 0, 0]);
  r.limb('weapon_r', 'iron', [wr[0], wr[1] - 0.08, wr[2]], [wr[0] - 0.04, wr[1] - 0.34, wr[2] + 0.04], 0.022, 0.018, 5);
  r.box('weapon_r', 'brass', [wr[0] - 0.04, wr[1] - 0.36, wr[2] + 0.04], [0.07, 0.08, 0.07]);

  return r.build();
}

// ============================================================================
// 5. THE PORCELAIN BRIDEGROOM (Boss, 2.30 m)
// ============================================================================
function buildPorcelainBridegroom() {
  const h = 2.30;
  const r = createHumanoidRig({
    name: 'porcelain_bridegroom',
    height: h,
    legLength: 1.16,
    hipWidth: 0.105,
    shoulderWidth: 0.22,
    shoulderY: 1.82,
    upperArmLength: 0.33,
    forearmLength: 0.31,
    handLength: 0.11,
    torsoHunch: 0.01,
    neckY: 1.93,
    headY: 2.11,
    weakpointParent: 'chest',
    weakpointOffset: [0, 0.05, 0.135],
  });

  const pPelvis = r.pos('pelvis');
  const pSpine = r.pos('spine');
  const pChest = r.pos('chest');
  const pNeck = r.pos('neck');
  const pHead = r.pos('head');
  const pJaw = r.pos('jaw');

  // --- Elongated Needle-Tall Teal Damask Legs & Pointed Aristocratic Shoes ---
  r.loft('pelvis', 'teal', [
    [pPelvis[1] - 0.08, 0.14, 0.105, 0, 0],
    [pPelvis[1] + 0.08, 0.13, 0.095, 0, 0],
  ], 6);
  for (const side of ['l', 'r']) {
    const th = r.pos(`thigh_${side}`);
    const kn = r.pos(`shin_${side}`);
    const ft = r.pos(`foot_${side}`);
    r.limb(`thigh_${side}`, 'teal', th, kn, 0.074, 0.056, 6);
    r.limb(`shin_${side}`, 'teal', kn, ft, 0.054, 0.038, 6);
    r.box(`foot_${side}`, 'dark', [ft[0], 0.036, ft[2] + 0.055], [0.082, 0.068, 0.24]);
  }

  // --- Ribbed Brass Waist Corset & Pale Exposed Upper Sternum ---
  r.loft('spine', 'brass', [
    [pSpine[1] - 0.10, 0.125, 0.098, 0, pSpine[2]],
    [pChest[1] - 0.04, 0.145, 0.112, 0, pChest[2]],
  ], 6);
  // Corset vertical boning ribs
  for (const bx of [-0.07, 0.0, 0.07]) {
    r.box('spine', 'iron', [bx, pSpine[1] + 0.02, pSpine[2] + 0.105], [0.012, 0.22, 0.016]);
  }
  // Upper chest pale porcelain ribcage backing
  r.loft('chest', 'porcelain', [
    [pChest[1] - 0.04, 0.142, 0.110, 0, pChest[2]],
    [pChest[1] + 0.18, 0.195, 0.122, 0, pChest[2]],
    [pNeck[1], 0.088, 0.076, 0, pNeck[2]],
  ], 6);

  // --- Floor-Sweeping Frayed Oxblood Velvet Tailcoat & Burial-Lace Train ---
  for (const sx of [-1, 1]) {
    // High-shouldered narrow oxblood coat flanks & pointed lapels
    r.box('chest', 'oxblood', [sx * 0.145, pChest[1] + 0.06, pChest[2] + 0.01], [0.11, 0.38, 0.20]);
    r.box('chest', 'oxblood', [sx * 0.11, pChest[1] + 0.16, pChest[2] + 0.115], [0.065, 0.17, 0.025], [0, sx * -0.25, sx * 0.22]);
    // Brass coat buttons
    for (let b = 0; b < 3; b++) {
      r.prism('chest', 'brass', [sx * 0.105, pChest[1] - 0.04 + b * 0.055, pChest[2] + 0.118], 0.012, 0.012, 0.012, 5, [Math.PI / 2, 0, 0]);
    }
    // Long floor-sweeping oxblood tailcoat panels
    r.loft('pelvis', 'oxblood', [
      [0.14, 0.11, 0.14, sx * 0.22, -0.05],
      [0.65, 0.095, 0.12, sx * 0.17, -0.03],
      [pPelvis[1] + 0.04, 0.08, 0.10, sx * 0.12, -0.01],
    ], 5, false, true);
    // Tattered ivory burial-lace bridal train flaring out past the hem
    r.loft('pelvis', 'linen', [
      [0.02, 0.18, 0.16, sx * 0.34, -0.14],
      [0.55, 0.12, 0.12, sx * 0.24, -0.11],
      [pPelvis[1] + 0.02, 0.08, 0.08, sx * 0.14, -0.09],
    ], 5, false, true);
  }
  // Flowing back velvet coat & wide ivory burial-lace veil train from head/shoulders to floor
  r.veil('pelvis', 'oxblood', [0, pChest[1] + 0.18, pChest[2] - 0.12], 0.32, 0.44, 1.55, 0.06);
  r.veil('head', 'linen', [pHead[0], pHead[1] + 0.14, pHead[2] - 0.09], 0.20, 0.62, 2.08, 0.08);

  // --- Signature Weakpoint: Open Brass-Framed Glowing Ember Heart-Locket Chest Cavity ---
  const wp = r.pos('weakpoint');
  // Recessed dark velvet cavity backing
  r.prism('weakpoint', 'velvet', [wp[0], wp[1], wp[2] - 0.012], 0.085, 0.095, 0.032, 6, [Math.PI / 2, 0, 0]);
  // Faceted heart-shaped brass outer frame (two upper lobes + lower point)
  r.prism('weakpoint', 'brass', [wp[0] - 0.042, wp[1] + 0.038, wp[2] + 0.005], 0.052, 0.052, 0.030, 6, [Math.PI / 2, 0, 0]);
  r.prism('weakpoint', 'brass', [wp[0] + 0.042, wp[1] + 0.038, wp[2] + 0.005], 0.052, 0.052, 0.030, 6, [Math.PI / 2, 0, 0]);
  r.blade('weakpoint', 'brass', [wp[0], wp[1] + 0.03, wp[2] + 0.005], [wp[0], wp[1] - 0.11, wp[2] + 0.005], 0.145, 0.032);
  // Glowing ember heart-core + inner candle taper inside the locket
  r.prism('weakpoint', 'ember', [wp[0], wp[1] + 0.005, wp[2] + 0.022], 0.054, 0.060, 0.024, 6, [Math.PI / 2, 0, 0]);
  r.prism('weakpoint', 'wax', [wp[0], wp[1] - 0.018, wp[2] + 0.034], 0.012, 0.010, 0.046, 5);
  r.prism('weakpoint', 'ember', [wp[0], wp[1] + 0.025, wp[2] + 0.036], 0.018, 0.003, 0.048, 5);
  // Hinged brass locket door swung open to +X (matching hero_boss.png!)
  r.prism('weakpoint', 'brass', [wp[0] + 0.125, wp[1] + 0.01, wp[2] + 0.022], 0.068, 0.072, 0.018, 6, [Math.PI / 2, 0.35, 0]);
  r.prism('weakpoint', 'oxblood', [wp[0] + 0.125, wp[1] + 0.01, wp[2] + 0.030], 0.046, 0.048, 0.010, 6, [Math.PI / 2, 0.35, 0]);

  // --- Long Sutured Neck, Cracked Porcelain Skull & Hinged Porcelain Jaw ---
  r.limb('neck', 'porcelain', [pNeck[0], pNeck[1] - 0.03, pNeck[2]], [pHead[0], pHead[1] - 0.06, pHead[2]], 0.046, 0.042, 6);
  r.box('neck', 'tissue', [pNeck[0], pNeck[1] + 0.04, pNeck[2] + 0.042], [0.016, 0.12, 0.014]);
  addSutures(r, 'neck', pNeck[0], pNeck[1] - 0.01, pNeck[1] + 0.09, pNeck[2] + 0.050, 5, 0.028);

  // Upper cracked porcelain cranium (on 'head' joint)
  r.loft('head', 'porcelain', [
    [pHead[1] - 0.025, 0.068, 0.082, pHead[0], pHead[2] + 0.01],
    [pHead[1] + 0.035, 0.082, 0.098, pHead[0], pHead[2] + 0.01],
    [pHead[1] + 0.115, 0.084, 0.096, pHead[0], pHead[2]],
    [pHead[1] + 0.175, 0.054, 0.062, pHead[0], pHead[2] - 0.005],
  ], 6);
  // Hollow dark eye sockets, nasal cavity & forehead porcelain cracks
  r.box('head', 'dark', [pHead[0] - 0.030, pHead[1] + 0.035, pHead[2] + 0.094], [0.028, 0.024, 0.018]);
  r.box('head', 'dark', [pHead[0] + 0.030, pHead[1] + 0.035, pHead[2] + 0.094], [0.028, 0.024, 0.018]);
  r.box('head', 'dark', [pHead[0], pHead[1] + 0.004, pHead[2] + 0.098], [0.016, 0.022, 0.016]);
  // Cracks across brow
  r.box('head', 'dark', [pHead[0] - 0.012, pHead[1] + 0.11, pHead[2] + 0.088], [0.007, 0.065, 0.008], [0, 0, 0.28]);
  r.box('head', 'dark', [pHead[0] + 0.024, pHead[1] + 0.09, pHead[2] + 0.088], [0.006, 0.045, 0.008], [0, 0, -0.35]);
  // Dark mouth interior & upper teeth ridge
  r.box('head', 'dark', [pHead[0], pHead[1] - 0.028, pHead[2] + 0.072], [0.068, 0.032, 0.042]);
  r.box('head', 'bone', [pHead[0], pHead[1] - 0.018, pHead[2] + 0.092], [0.056, 0.012, 0.012]);

  // Separate Hinged Cracked Porcelain Jaw (on 'jaw' joint so it clacks open in MD3!)
  r.box('jaw', 'porcelain', [pJaw[0], pJaw[1] - 0.026, pJaw[2] + 0.016], [0.082, 0.052, 0.078]);
  r.box('jaw', 'bone', [pJaw[0], pJaw[1] - 0.004, pJaw[2] + 0.046], [0.054, 0.012, 0.012]);
  // Tarnished brass jaw hinge-pins on both sides
  for (const sx of [-1, 1]) {
    r.prism('jaw', 'brass', [pJaw[0] + sx * 0.054, pJaw[1] + 0.006, pJaw[2] - 0.005], 0.014, 0.014, 0.022, 5, [0, 0, Math.PI / 2]);
    r.box('jaw', 'dark', [pJaw[0] + sx * 0.036, pJaw[1] - 0.025, pJaw[2] + 0.050], [0.008, 0.046, 0.008]);
  }

  // --- Gaunt Elongated Arms & Ceremonial Rapier ---
  for (const side of ['l', 'r']) {
    const sh = r.pos(`shoulder_${side}`);
    const ua = r.pos(`upper_arm_${side}`);
    const fa = r.pos(`forearm_${side}`);
    const ha = r.pos(`hand_${side}`);
    const wpPos = r.pos(`weapon_${side}`);

    r.limb(`shoulder_${side}`, 'oxblood', sh, ua, 0.072, 0.058, 6);
    r.limb(`upper_arm_${side}`, 'oxblood', ua, fa, 0.054, 0.042, 6);
    r.limb(`forearm_${side}`, 'oxblood', fa, ha, 0.044, 0.042, 6);
    // Tall velvet/brass cuff + tattered lace ruffle
    r.prism(`forearm_${side}`, 'velvet', [ha[0] + (side === 'l' ? -0.035 : 0.035), ha[1], ha[2]], 0.050, 0.054, 0.075, 6, [0, 0, Math.PI / 2]);
    r.prism(`hand_${side}`, 'linen', ha, 0.042, 0.048, 0.036, 6, [0, 0, Math.PI / 2]);
    // Gaunt pale porcelain claw-like hand
    r.limb(`hand_${side}`, 'porcelain', ha, wpPos, 0.030, 0.020, 5);
  }

  // Needle-long ornate tarnished silver-brass ceremonial rapier on right hand
  const wr = r.pos('weapon_r');
  addRapier(r, 'weapon_r', wr, [-0.14, -0.94, 0.24], 0.96, 1.12);

  return r.build();
}

// ============================================================================
// Build & Export All 5 Enemy Pairs
// ============================================================================
const ROSTER = [
  { slug: 'veil_stitched_mourner', build: buildVeilStitchedMourner, style: 'skirmisher', hunch: 0.14 },
  { slug: 'candelabra_needle_valet', build: buildCandelabraNeedleValet, style: 'ranged', hunch: 0.10 },
  { slug: 'split_clavicle_fencer', build: buildSplitClavicleFencer, style: 'duelist', hunch: 0.04 },
  { slug: 'coffin_lintel_pallbearer', build: buildCoffinLintelPallbearer, style: 'brute', hunch: 0.12 },
  { slug: 'porcelain_bridegroom', build: buildPorcelainBridegroom, style: 'boss', hunch: 0.05 },
];

async function main() {
  console.log(`Building 06_vesper_bridegrooms (${ROSTER.length} models) -> ${OUT_DIR}`);
  const summary = [];
  for (const item of ROSTER) {
    const built = item.build();
    const res = await exportEnemyPair(built, OUT_DIR, item.slug, { style: item.style, hunch: item.hunch });
    summary.push({
      slug: item.slug,
      style: item.style,
      triangles: built.triangles,
      joints: built.bones.length,
      bounds: built.bounds.size.map((v) => Number(v.toFixed(3))),
      glbBytes: res.glb.bytes,
      md3Bytes: res.md3.bytes,
    });
    console.log(
      `  [ok] ${item.slug.padEnd(26)} tris=${String(built.triangles).padStart(4)}  joints=${built.bones.length}  bounds=${built.bounds.size.map((v) => v.toFixed(2)).join('x')}m`
    );
  }
  console.log(JSON.stringify({ ok: true, count: summary.length, models: summary }, null, 2));
}

main().catch((err) => {
  console.error(err);
  process.exit(1);
});
