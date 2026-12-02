// Generator for Vesper Ossuary Alternate Enemy Roster 05: The Cistern Drowned
// Outputs 5 PSX/Saturn low-poly T-posed rigged .glb + animated .md3 pairs into ./models/

import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { createHumanoidRig, exportEnemyPair, MATERIALS } from '../shared/psx_kit.mjs';

const __dirname = dirname(fileURLToPath(import.meta.url));
const OUT_DIR = join(__dirname, 'models');

// Shared palette tints for waterlogged Cistern Drowned look
const TINT_DROWNED_SKIN = [0.78, 0.83, 0.91]; // bruised pale macerated flesh over linen
const TINT_PALE_FACE    = [0.82, 0.85, 0.90];
const TINT_WET_LINEN    = [0.76, 0.74, 0.68];
const TINT_CANVAS_SUIT  = [0.64, 0.67, 0.57]; // murky olive-grey waterlogged canvas
const TINT_VERDIGRIS    = [0.76, 0.94, 0.88]; // corroded teal patina
const TINT_BILE_GLOW    = [0.78, 1.00, 0.48]; // green-amber cistern lantern backlight
const TINT_RUST         = [0.82, 0.62, 0.52]; // rusted iron

// Helper: add a ring of rivets/bolts around a circular collar
function addCollarBolts(r, joint, center, rx, rz, count = 8, mat = 'brass', size = 0.015) {
  const [cx, cy, cz] = center;
  for (let i = 0; i < count; i++) {
    const a = (i / count) * Math.PI * 2;
    r.box(joint, mat, [cx + Math.sin(a) * rx, cy, cz + Math.cos(a) * rz], [size, size, size]);
  }
}

// Helper: add a faceted chain hanging along a 3D polyline
function addChain(r, joint, points, linkR = 0.012, mat = 'iron', tint = TINT_RUST) {
  for (let i = 0; i < points.length - 1; i++) {
    r.limb(joint, mat, points[i], points[i + 1], linkR, linkR, 4, tint);
    const mid = [
      (points[i][0] + points[i + 1][0]) * 0.5,
      (points[i][1] + points[i + 1][1]) * 0.5,
      (points[i][2] + points[i + 1][2]) * 0.5,
    ];
    r.box(joint, mat, mid, [linkR * 2.2, linkR * 1.4, linkR * 2.2], [0, i * 0.7, 0], tint);
  }
}

// ============================================================================
// 1. Shroud-Bound Drifter (Skirmisher / Flanker — 1.68 m)
// ============================================================================
function buildShroudBoundDrifter() {
  const r = createHumanoidRig({
    name: 'shroud_bound_drifter',
    height: 1.68,
    legLength: 0.82,
    hipWidth: 0.10,
    shoulderWidth: 0.19,
    shoulderY: 1.33,
    upperArmLength: 0.27,
    forearmLength: 0.25,
    handLength: 0.10,
    torsoHunch: 0.065,
    neckY: 1.41,
    headY: 1.52,
    weakpointParent: 'neck',
    weakpointOffset: [0, -0.02, 0.085],
  });

  const pPelvis = r.pos('pelvis');
  const pSpine = r.pos('spine');
  const pChest = r.pos('chest');
  const pNeck = r.pos('neck');
  const pHead = r.pos('head');

  // Torso tightly bound in oxblood-stained wet linen shroud
  r.loft('pelvis', 'oxblood', [
    [pPelvis[1] - 0.08, 0.135, 0.10, 0, 0],
    [pPelvis[1] + 0.08, 0.125, 0.095, 0, 0.01],
  ], 6);
  r.loft('spine', 'oxblood', [
    [pSpine[1] - 0.09, 0.12, 0.095, 0, pSpine[2]],
    [pChest[1] - 0.04, 0.15, 0.115, 0, pChest[2]],
  ], 6);
  r.loft('chest', 'oxblood', [
    [pChest[1] - 0.04, 0.15, 0.115, 0, pChest[2]],
    [pChest[1] + 0.12, 0.185, 0.125, 0, pChest[2]],
    [pNeck[1], 0.095, 0.08, 0, pNeck[2]],
  ], 6);

  // Criss-cross stained linen shroud wraps & leather binding straps across torso
  r.ribbon('chest', 'linen', [
    r.pos('chest', [-0.17, 0.12, 0.09]),
    r.pos('chest', [0.0, 0.02, 0.135]),
    r.pos('spine', [0.14, -0.04, 0.10]),
  ], 0.055, 0.014, TINT_WET_LINEN);
  r.ribbon('chest', 'linen', [
    r.pos('chest', [0.17, 0.11, 0.09]),
    r.pos('chest', [0.0, 0.01, 0.14]),
    r.pos('spine', [-0.14, -0.05, 0.10]),
  ], 0.055, 0.014, TINT_WET_LINEN);
  r.prism('spine', 'hide', r.pos('spine', [0, 0.03, 0]), 0.145, 0.148, 0.045, 6);
  r.prism('pelvis', 'hide', r.pos('pelvis', [0, 0.03, 0]), 0.145, 0.142, 0.04, 6);
  r.box('pelvis', 'brass', r.pos('pelvis', [0.04, 0.03, 0.11]), [0.042, 0.042, 0.02]);

  // Split-suture throat seam weakpoint beneath shroud collar
  r.prism('neck', 'linen', r.pos('neck', [0, 0.02, 0]), 0.055, 0.052, 0.10, 6, [0, 0, 0], TINT_DROWNED_SKIN);
  r.box('weakpoint', 'tissue', r.pos('weakpoint', [0, 0, 0]), [0.06, 0.055, 0.025]);
  for (const sx of [-0.018, 0, 0.018]) {
    r.box('weakpoint', 'bone', r.pos('weakpoint', [sx, 0, 0.014]), [0.008, 0.03, 0.008], [0, 0, 0.25]);
  }

  // Shroud-wrapped head with wet blood-stained mouth slit
  r.loft('head', 'oxblood', [
    [pHead[1] - 0.08, 0.072, 0.085, pHead[0], pHead[2]],
    [pHead[1] + 0.01, 0.092, 0.105, pHead[0], pHead[2]],
    [pHead[1] + 0.10, 0.086, 0.095, pHead[0], pHead[2]],
    [pHead[1] + 0.145, 0.045, 0.052, pHead[0], pHead[2]],
  ], 6);
  // Gauze bandage bands around skull
  r.prism('head', 'linen', [pHead[0], pHead[1] + 0.055, pHead[2]], 0.096, 0.094, 0.035, 6, [0.12, 0, 0.1], TINT_WET_LINEN);
  r.prism('head', 'linen', [pHead[0], pHead[1] - 0.015, pHead[2]], 0.094, 0.091, 0.028, 6, [-0.1, 0, -0.08], TINT_WET_LINEN);
  // Wet glistening mouth-slit & sunken dark eyes
  r.box('head', 'tissue', [pHead[0], pHead[1] - 0.03, pHead[2] + 0.095], [0.05, 0.024, 0.018]);
  r.box('head', 'dark', [pHead[0] - 0.032, pHead[1] + 0.02, pHead[2] + 0.095], [0.024, 0.014, 0.016]);
  r.box('head', 'dark', [pHead[0] + 0.032, pHead[1] + 0.02, pHead[2] + 0.095], [0.024, 0.014, 0.016]);

  // Draped wet oxblood shroud loincloth & trailing tattered ribbons
  r.veil('pelvis', 'oxblood', r.pos('pelvis', [0, -0.02, 0.08]), 0.19, 0.25, 0.46, 0.04);
  r.veil('pelvis', 'oxblood', r.pos('pelvis', [0, -0.02, -0.08]), 0.20, 0.27, 0.50, 0.04);
  r.ribbon('chest', 'oxblood', [
    r.pos('chest', [-0.16, 0.08, -0.08]),
    r.pos('spine', [-0.18, -0.10, -0.12]),
    r.pos('pelvis', [-0.20, -0.26, -0.14]),
  ], 0.06, 0.012);
  r.ribbon('chest', 'oxblood', [
    r.pos('chest', [0.16, 0.08, -0.08]),
    r.pos('spine', [0.18, -0.12, -0.12]),
    r.pos('pelvis', [0.19, -0.28, -0.13]),
  ], 0.06, 0.012);

  // Bruised pale arms with oxblood wrist bindings
  for (const side of ['l', 'r']) {
    const sgn = side === 'l' ? 1 : -1;
    const sh = r.pos(`shoulder_${side}`);
    const ua = r.pos(`upper_arm_${side}`);
    const fa = r.pos(`forearm_${side}`);
    const ha = r.pos(`hand_${side}`);
    const wp = r.pos(`weapon_${side}`);

    r.limb(`shoulder_${side}`, 'oxblood', sh, ua, 0.065, 0.058, 6);
    r.limb(`upper_arm_${side}`, 'linen', ua, fa, 0.052, 0.044, 6, TINT_DROWNED_SKIN);
    r.limb(`forearm_${side}`, 'linen', fa, ha, 0.042, 0.034, 6, TINT_DROWNED_SKIN);
    r.limb(`hand_${side}`, 'linen', ha, wp, 0.032, 0.024, 5, TINT_DROWNED_SKIN);

    // Wet oxblood linen arm & wrist wrappings
    r.prism(`upper_arm_${side}`, 'oxblood', [(ua[0] + fa[0]) * 0.5, ua[1], ua[2]], 0.054, 0.052, 0.08, 6, [0, 0, Math.PI / 2]);
    r.prism(`forearm_${side}`, 'oxblood', [(fa[0] + ha[0]) * 0.5, fa[1], fa[2]], 0.044, 0.041, 0.10, 6, [0, 0, Math.PI / 2]);

    // Rusted bone-hook lashed to wrist (longer primary on right, shorter flank hook on left)
    const hookLen = side === 'r' ? 0.34 : 0.24;
    r.limb(`weapon_${side}`, 'bone', wp, [wp[0] + sgn * hookLen * 0.55, wp[1], wp[2] + 0.03], 0.018, 0.014, 5);
    r.horn(`weapon_${side}`, 'iron', [wp[0] + sgn * hookLen * 0.45, wp[1], wp[2] + 0.03], [sgn * 0.6, -0.35, 0.72], hookLen * 0.85, 0.018, 1.35, 4, 5, TINT_RUST);
    // Secondary barb tine
    r.horn(`weapon_${side}`, 'bone', [wp[0] + sgn * hookLen * 0.35, wp[1], wp[2] + 0.02], [sgn * 0.4, 0.45, 0.6], 0.11, 0.012, 0.7, 3, 4);
  }

  // Bruised pale legs with wrapped shins & bare drowned feet
  for (const side of ['l', 'r']) {
    const th = r.pos(`thigh_${side}`);
    const kn = r.pos(`shin_${side}`);
    const ft = r.pos(`foot_${side}`);
    r.limb(`thigh_${side}`, 'linen', th, kn, 0.072, 0.054, 6, TINT_DROWNED_SKIN);
    r.limb(`shin_${side}`, 'linen', kn, ft, 0.050, 0.038, 6, TINT_DROWNED_SKIN);
    // Bandage wraps on thigh and calf
    r.prism(`thigh_${side}`, 'linen', [th[0], (th[1] + kn[1]) * 0.55, th[2]], 0.068, 0.064, 0.11, 6, [0, 0, 0], TINT_WET_LINEN);
    r.prism(`shin_${side}`, 'oxblood', [kn[0], (kn[1] + ft[1]) * 0.52, kn[2]], 0.052, 0.048, 0.13, 6);
    r.box(`foot_${side}`, 'linen', [ft[0], ft[1] * 0.5, ft[2] + 0.04], [0.082, 0.058, 0.19], [0, 0, 0], TINT_DROWNED_SKIN);
  }

  return r.build();
}

// ============================================================================
// 2. Phial-Lung Spitter (Ranged — Pressurized Volley — 1.78 m)
// ============================================================================
function buildPhialLungSpitter() {
  const r = createHumanoidRig({
    name: 'phial_lung_spitter',
    height: 1.78,
    legLength: 0.86,
    hipWidth: 0.105,
    shoulderWidth: 0.21,
    shoulderY: 1.40,
    upperArmLength: 0.29,
    forearmLength: 0.27,
    handLength: 0.105,
    torsoHunch: 0.045,
    neckY: 1.49,
    headY: 1.60,
    weakpointParent: 'chest',
    weakpointOffset: [0, 0.01, 0.145],
  });

  const pPelvis = r.pos('pelvis');
  const pSpine = r.pos('spine');
  const pChest = r.pos('chest');
  const pNeck = r.pos('neck');
  const pHead = r.pos('head');

  // Bare pale bruised torso & dark damp trousers
  r.loft('pelvis', 'dark', [
    [pPelvis[1] - 0.08, 0.145, 0.11, 0, 0],
    [pPelvis[1] + 0.07, 0.138, 0.105, 0, 0],
  ], 6);
  r.loft('spine', 'linen', [
    [pSpine[1] - 0.09, 0.13, 0.10, 0, pSpine[2]],
    [pChest[1] - 0.04, 0.16, 0.125, 0, pChest[2]],
  ], 6, true, true, TINT_DROWNED_SKIN);
  r.loft('chest', 'linen', [
    [pChest[1] - 0.04, 0.16, 0.125, 0, pChest[2]],
    [pChest[1] + 0.14, 0.20, 0.14, 0, pChest[2]],
    [pNeck[1], 0.105, 0.09, 0, pNeck[2]],
  ], 6, true, true, TINT_DROWNED_SKIN);

  // Surgical sternum suture seam & glowing central glass manifold weakpoint
  r.box('chest', 'tissue', r.pos('chest', [0, 0.0, 0.13]), [0.045, 0.22, 0.02]);
  for (let i = -3; i <= 3; i++) {
    r.box('chest', 'iron', r.pos('chest', [0, i * 0.032, 0.142]), [0.055, 0.008, 0.008], [0, 0, (i % 2) * 0.2 - 0.1]);
  }
  r.phial('weakpoint', 'glass', r.pos('weakpoint', [0, 0, 0]), 0.046, 0.14, [0, 0, 0], 'ember');
  r.prism('weakpoint', 'membrane', r.pos('weakpoint', [0, 0, 0.01]), 0.052, 0.052, 0.06, 6, [0, 0, 0], TINT_BILE_GLOW);

  // Corroded verdigris-brass collar bolted around neck and upper chest
  r.loft('chest', 'teal', [
    [pNeck[1] - 0.10, 0.195, 0.155, 0, pNeck[2] + 0.01],
    [pNeck[1] - 0.02, 0.135, 0.125, 0, pNeck[2] + 0.01],
    [pNeck[1] + 0.08, 0.125, 0.12, 0, pNeck[2]],
  ], 8, false, false, TINT_VERDIGRIS);
  r.prism('chest', 'brass', [0, pNeck[1] + 0.08, pNeck[2]], 0.13, 0.13, 0.024, 8);
  addCollarBolts(r, 'chest', [0, pNeck[1] - 0.07, pNeck[2] + 0.01], 0.185, 0.145, 8, 'brass', 0.018);

  // Pressurized teal/green-amber glass phials sutured around collar & chest
  // 2 shoulder collar phials jutting outward
  r.phial('chest', 'glass', r.pos('chest', [-0.20, 0.22, -0.02]), 0.036, 0.19, [0.15, 0, 0.58], 'teal');
  r.phial('chest', 'glass', r.pos('chest', [0.20, 0.22, -0.02]), 0.036, 0.19, [0.15, 0, -0.58], 'teal');
  // 4 chest-sutured angled phials (2 upper, 2 lower, matching lineup.png)
  r.phial('chest', 'glass', r.pos('chest', [-0.11, 0.03, 0.13]), 0.032, 0.15, [0.22, 0.1, 0.65], 'teal');
  r.phial('chest', 'glass', r.pos('chest', [0.11, 0.03, 0.13]), 0.032, 0.15, [0.22, -0.1, -0.65], 'teal');
  r.phial('spine', 'glass', r.pos('spine', [-0.08, 0.04, 0.125]), 0.030, 0.14, [0.18, 0.1, 0.32], 'teal');
  r.phial('spine', 'glass', r.pos('spine', [0.08, 0.04, 0.125]), 0.030, 0.14, [0.18, -0.1, -0.32], 'teal');

  // Dorsal brass siphon pipes & pressure tank on upper back
  r.prism('chest', 'brass', r.pos('chest', [0, 0.08, -0.16]), 0.075, 0.07, 0.24, 6);
  r.limb('chest', 'teal', r.pos('chest', [-0.06, 0.18, -0.15]), r.pos('chest', [-0.15, 0.28, -0.06]), 0.02, 0.018, 5, TINT_VERDIGRIS);
  r.limb('chest', 'teal', r.pos('chest', [0.06, 0.18, -0.15]), r.pos('chest', [0.15, 0.28, -0.06]), 0.02, 0.018, 5, TINT_VERDIGRIS);

  // Gaunt sunken corpse head
  r.limb('neck', 'linen', [0, pNeck[1] - 0.02, pNeck[2]], [0, pHead[1] - 0.05, pHead[2]], 0.052, 0.048, 6, TINT_DROWNED_SKIN);
  r.loft('head', 'linen', [
    [pHead[1] - 0.085, 0.068, 0.082, pHead[0], pHead[2]],
    [pHead[1] + 0.01, 0.086, 0.10, pHead[0], pHead[2]],
    [pHead[1] + 0.11, 0.082, 0.092, pHead[0], pHead[2]],
    [pHead[1] + 0.15, 0.045, 0.052, pHead[0], pHead[2]],
  ], 6, true, true, TINT_PALE_FACE);
  // Damp disheveled hair cap & sunken dark eyes/mouth
  r.loft('head', 'dark', [
    [pHead[1] + 0.05, 0.088, 0.098, pHead[0], pHead[2] - 0.012],
    [pHead[1] + 0.12, 0.086, 0.096, pHead[0], pHead[2] - 0.01],
    [pHead[1] + 0.16, 0.050, 0.055, pHead[0], pHead[2] - 0.005],
  ], 6);
  r.box('head', 'dark', [pHead[0] - 0.028, pHead[1] + 0.02, pHead[2] + 0.092], [0.024, 0.016, 0.015]);
  r.box('head', 'dark', [pHead[0] + 0.028, pHead[1] + 0.02, pHead[2] + 0.092], [0.024, 0.016, 0.015]);
  r.box('head', 'tissue', [pHead[0], pHead[1] - 0.04, pHead[2] + 0.084], [0.042, 0.022, 0.016]);

  // Arms + corroded brass siphon nozzle in right hand
  for (const side of ['l', 'r']) {
    const sh = r.pos(`shoulder_${side}`);
    const ua = r.pos(`upper_arm_${side}`);
    const fa = r.pos(`forearm_${side}`);
    const ha = r.pos(`hand_${side}`);
    const wp = r.pos(`weapon_${side}`);

    r.limb(`shoulder_${side}`, 'linen', sh, ua, 0.068, 0.058, 6, TINT_DROWNED_SKIN);
    r.limb(`upper_arm_${side}`, 'linen', ua, fa, 0.054, 0.044, 6, TINT_DROWNED_SKIN);
    r.limb(`forearm_${side}`, 'linen', fa, ha, 0.042, 0.034, 6, TINT_DROWNED_SKIN);
    r.limb(`hand_${side}`, 'linen', ha, wp, 0.033, 0.024, 5, TINT_DROWNED_SKIN);
  }

  // Corroded brass siphon nozzle + pressurized bulb on weapon_r
  const wr = r.pos('weapon_r');
  r.prism('weapon_r', 'brass', [wr[0] - 0.12, wr[1], wr[2] + 0.03], 0.038, 0.026, 0.30, 6, [0, 0, Math.PI / 2]);
  r.prism('weapon_r', 'teal', [wr[0] - 0.28, wr[1], wr[2] + 0.03], 0.048, 0.022, 0.11, 6, [0, 0, Math.PI / 2], TINT_VERDIGRIS);
  r.phial('weapon_r', 'glass', [wr[0] - 0.06, wr[1] + 0.06, wr[2] + 0.03], 0.030, 0.13, [0, 0, 0.3], 'teal');
  // Pressure valve wheel on left hand
  const wl = r.pos('weapon_l');
  r.prism('weapon_l', 'brass', [wl[0] + 0.05, wl[1], wl[2] + 0.03], 0.055, 0.055, 0.018, 6, [Math.PI / 2, 0, 0]);
  r.box('weapon_l', 'iron', [wl[0] + 0.05, wl[1], wl[2] + 0.03], [0.11, 0.016, 0.016]);
  r.box('weapon_l', 'iron', [wl[0] + 0.05, wl[1], wl[2] + 0.03], [0.016, 0.11, 0.016]);

  // Damp dark trousers & bare pale feet
  for (const side of ['l', 'r']) {
    const th = r.pos(`thigh_${side}`);
    const kn = r.pos(`shin_${side}`);
    const ft = r.pos(`foot_${side}`);
    r.limb(`thigh_${side}`, 'dark', th, kn, 0.082, 0.066, 6);
    r.limb(`shin_${side}`, 'dark', kn, [ft[0], ft[1] + 0.08, ft[2]], 0.064, 0.052, 6);
    r.limb(`shin_${side}`, 'linen', [ft[0], ft[1] + 0.08, ft[2]], ft, 0.040, 0.036, 6, TINT_DROWNED_SKIN);
    r.box(`foot_${side}`, 'linen', [ft[0], ft[1] * 0.5, ft[2] + 0.04], [0.088, 0.06, 0.20], [0, 0, 0], TINT_DROWNED_SKIN);
  }

  return r.build();
}

// ============================================================================
// 3. Gaff-Hook Dredger (Melee Guard / Counter Duelist — 1.92 m)
// ============================================================================
function buildGaffHookDredger() {
  const r = createHumanoidRig({
    name: 'gaff_hook_dredger',
    height: 1.92,
    legLength: 0.94,
    hipWidth: 0.115,
    shoulderWidth: 0.225,
    shoulderY: 1.52,
    upperArmLength: 0.30,
    forearmLength: 0.28,
    handLength: 0.11,
    torsoHunch: 0.025,
    neckY: 1.60,
    headY: 1.72,
    weakpointParent: 'neck',
    weakpointOffset: [0, -0.025, 0.095],
  });

  const pPelvis = r.pos('pelvis');
  const pSpine = r.pos('spine');
  const pChest = r.pos('chest');
  const pNeck = r.pos('neck');
  const pHead = r.pos('head');

  // Bruised waterlogged torso + tattered oilcloth/hide dredger smock
  r.loft('pelvis', 'hide', [
    [pPelvis[1] - 0.08, 0.16, 0.12, 0, 0],
    [pPelvis[1] + 0.08, 0.15, 0.115, 0, 0],
  ], 6);
  r.loft('spine', 'hide', [
    [pSpine[1] - 0.10, 0.145, 0.11, 0, pSpine[2]],
    [pChest[1] - 0.05, 0.175, 0.13, 0, pChest[2]],
  ], 6);
  r.loft('chest', 'hide', [
    [pChest[1] - 0.05, 0.175, 0.13, 0, pChest[2]],
    [pChest[1] + 0.14, 0.215, 0.145, 0, pChest[2]],
    [pNeck[1], 0.115, 0.095, 0, pNeck[2]],
  ], 6);

  // Tattered smock skirt flaps & oxblood waist sash
  r.prism('pelvis', 'oxblood', r.pos('pelvis', [0, 0.03, 0]), 0.168, 0.165, 0.06, 6);
  r.veil('pelvis', 'hide', r.pos('pelvis', [0, -0.01, 0.10]), 0.24, 0.34, 0.56, 0.05);
  r.veil('pelvis', 'hide', r.pos('pelvis', [0, -0.01, -0.10]), 0.26, 0.36, 0.60, 0.05);
  // Hip specimen phials (from hero_duelist.png) & dangling meat hooks on smock
  r.phial('pelvis', 'glass', r.pos('pelvis', [0.16, 0.02, 0.08]), 0.028, 0.12, [0.1, 0, -0.2], 'teal');
  r.phial('pelvis', 'glass', r.pos('pelvis', [0.12, 0.01, 0.12]), 0.026, 0.11, [0.15, 0, -0.1], 'teal');
  r.horn('chest', 'iron', r.pos('chest', [-0.07, 0.01, 0.15]), [0, -1, 0.2], 0.13, 0.012, 1.5, 4, 4, TINT_RUST);
  r.horn('chest', 'iron', r.pos('chest', [0.08, -0.02, 0.15]), [0, -1, 0.2], 0.12, 0.012, 1.5, 4, 4, TINT_RUST);

  // Broad corroded verdigris-brass diving collar bolted into collarbones
  r.loft('chest', 'brass', [
    [pNeck[1] - 0.11, 0.235, 0.18, 0, pNeck[2] + 0.01],
    [pNeck[1] - 0.03, 0.165, 0.145, 0, pNeck[2] + 0.01],
    [pNeck[1] + 0.06, 0.145, 0.135, 0, pNeck[2]],
  ], 8);
  r.prism('chest', 'teal', [0, pNeck[1] - 0.05, pNeck[2] + 0.01], 0.215, 0.16, 0.075, 8, [0, 0, 0], TINT_VERDIGRIS);
  addCollarBolts(r, 'chest', [0, pNeck[1] - 0.08, pNeck[2] + 0.01], 0.22, 0.168, 8, 'brass', 0.020);

  // Exposed bruised clavicle / jugular weakpoint beneath collar rim
  r.limb('neck', 'linen', [0, pNeck[1] - 0.03, pNeck[2]], [0, pHead[1] - 0.05, pHead[2]], 0.058, 0.052, 6, TINT_DROWNED_SKIN);
  r.box('weakpoint', 'tissue', r.pos('weakpoint', [0, 0, 0]), [0.075, 0.055, 0.03]);

  // Macerated pale head with wet dark stringy hair
  r.loft('head', 'linen', [
    [pHead[1] - 0.09, 0.074, 0.088, pHead[0], pHead[2]],
    [pHead[1] + 0.01, 0.094, 0.108, pHead[0], pHead[2]],
    [pHead[1] + 0.115, 0.088, 0.098, pHead[0], pHead[2]],
    [pHead[1] + 0.16, 0.048, 0.054, pHead[0], pHead[2]],
  ], 6, true, true, TINT_PALE_FACE);
  r.loft('head', 'dark', [
    [pHead[1] - 0.01, 0.098, 0.106, pHead[0], pHead[2] - 0.015],
    [pHead[1] + 0.11, 0.094, 0.104, pHead[0], pHead[2] - 0.012],
    [pHead[1] + 0.165, 0.055, 0.06, pHead[0], pHead[2] - 0.008],
  ], 6);
  r.box('head', 'dark', [pHead[0] - 0.03, pHead[1] + 0.02, pHead[2] + 0.098], [0.026, 0.016, 0.016]);
  r.box('head', 'dark', [pHead[0] + 0.03, pHead[1] + 0.02, pHead[2] + 0.098], [0.026, 0.016, 0.016]);

  // Bruised pale arms with tattered sleeves & hemp/oxblood wrist wraps
  for (const side of ['l', 'r']) {
    const sh = r.pos(`shoulder_${side}`);
    const ua = r.pos(`upper_arm_${side}`);
    const fa = r.pos(`forearm_${side}`);
    const ha = r.pos(`hand_${side}`);
    const wp = r.pos(`weapon_${side}`);

    r.limb(`shoulder_${side}`, 'hide', sh, ua, 0.082, 0.074, 6);
    r.limb(`upper_arm_${side}`, 'linen', ua, fa, 0.060, 0.050, 6, TINT_DROWNED_SKIN);
    r.limb(`forearm_${side}`, 'linen', fa, ha, 0.048, 0.038, 6, TINT_DROWNED_SKIN);
    r.limb(`hand_${side}`, 'linen', ha, wp, 0.036, 0.026, 5, TINT_DROWNED_SKIN);
    r.prism(`forearm_${side}`, 'oxblood', [(fa[0] + ha[0]) * 0.5, fa[1], fa[2]], 0.052, 0.046, 0.11, 6, [0, 0, Math.PI / 2]);
  }

  // Long rusted harpoon-gaff polearm in weapon_r (vertical/forward-angled for unmistakable silhouette)
  const wr = r.pos('weapon_r');
  const shaftTop = [wr[0] - 0.08, wr[1] + 0.88, wr[2] + 0.24];
  const shaftBot = [wr[0] + 0.05, wr[1] - 0.72, wr[2] - 0.14];
  r.limb('weapon_r', 'wood', shaftBot, shaftTop, 0.020, 0.018, 6);
  // Brass ferrules along shaft
  r.prism('weapon_r', 'brass', [wr[0] - 0.04, wr[1] + 0.45, wr[2] + 0.12], 0.026, 0.026, 0.06, 6);
  r.prism('weapon_r', 'brass', [wr[0] - 0.07, wr[1] + 0.82, wr[2] + 0.22], 0.028, 0.026, 0.07, 6);
  // Barbed harpoon spearhead at top
  r.blade('weapon_r', 'iron', shaftTop, [shaftTop[0] - 0.03, shaftTop[1] + 0.34, shaftTop[2] + 0.08], 0.075, 0.018, 0.05, TINT_RUST);
  // Crescent gaff hook curving off the harpoon head
  r.horn('weapon_r', 'iron', [shaftTop[0], shaftTop[1] + 0.06, shaftTop[2] + 0.02], [0.2, 0.4, 0.9], 0.28, 0.020, 1.55, 5, 5, TINT_RUST);
  // Bone retrieval hook at butt end
  r.horn('weapon_r', 'iron', shaftBot, [-0.3, -0.7, 0.6], 0.20, 0.016, 1.45, 4, 4, TINT_RUST);

  // Secondary short bone-handled gaff hook in weapon_l (echoing hero_duelist.png)
  const wl = r.pos('weapon_l');
  r.limb('weapon_l', 'bone', [wl[0] - 0.04, wl[1] - 0.05, wl[2] - 0.06], [wl[0] + 0.06, wl[1] + 0.08, wl[2] + 0.22], 0.018, 0.016, 5);
  r.horn('weapon_l', 'iron', [wl[0] + 0.06, wl[1] + 0.08, wl[2] + 0.22], [0.15, -0.25, 0.95], 0.22, 0.018, 1.65, 4, 4, TINT_RUST);

  // Heavy drenched boots & legs
  for (const side of ['l', 'r']) {
    const th = r.pos(`thigh_${side}`);
    const kn = r.pos(`shin_${side}`);
    const ft = r.pos(`foot_${side}`);
    r.limb(`thigh_${side}`, 'dark', th, kn, 0.084, 0.064, 6);
    r.limb(`shin_${side}`, 'iron', kn, ft, 0.060, 0.048, 6, TINT_RUST);
    r.box(`foot_${side}`, 'iron', [ft[0], ft[1] * 0.5, ft[2] + 0.045], [0.10, 0.075, 0.23], [0, 0, 0], TINT_RUST);
  }

  return r.build();
}

// ============================================================================
// 4. Brass-Helm Diver (Heavy Brute / Lane Blocker — 2.10 m)
// ============================================================================
function buildBrassHelmDiver() {
  const r = createHumanoidRig({
    name: 'brass_helm_diver',
    height: 2.10,
    legLength: 0.96,
    hipWidth: 0.15,
    shoulderWidth: 0.29,
    shoulderY: 1.62,
    upperArmLength: 0.34,
    forearmLength: 0.31,
    handLength: 0.125,
    torsoHunch: 0.04,
    neckY: 1.72,
    headY: 1.88,
    weakpointParent: 'head',
    weakpointOffset: [0, 0.02, 0.185],
  });

  const pPelvis = r.pos('pelvis');
  const pSpine = r.pos('spine');
  const pChest = r.pos('chest');
  const pNeck = r.pos('neck');
  const pHead = r.pos('head');

  // Heavy waterlogged canvas diving suit (hulking bulk)
  r.loft('pelvis', 'linen', [
    [pPelvis[1] - 0.10, 0.22, 0.165, 0, 0],
    [pPelvis[1] + 0.10, 0.215, 0.16, 0, 0],
  ], 6, true, true, TINT_CANVAS_SUIT);
  r.loft('spine', 'linen', [
    [pSpine[1] - 0.11, 0.215, 0.165, 0, pSpine[2]],
    [pChest[1] - 0.05, 0.255, 0.19, 0, pChest[2]],
  ], 6, true, true, TINT_CANVAS_SUIT);
  r.loft('chest', 'linen', [
    [pChest[1] - 0.05, 0.255, 0.19, 0, pChest[2]],
    [pChest[1] + 0.16, 0.295, 0.205, 0, pChest[2]],
    [pNeck[1], 0.18, 0.165, 0, pNeck[2]],
  ], 6, true, true, TINT_CANVAS_SUIT);

  // Heavy weighted belt, leather harness straps & iron buckle
  r.prism('pelvis', 'hide', r.pos('pelvis', [0, 0.06, 0]), 0.23, 0.23, 0.08, 6);
  r.box('pelvis', 'iron', r.pos('pelvis', [0, 0.06, 0.175]), [0.095, 0.085, 0.03]);
  r.ribbon('chest', 'hide', [
    r.pos('chest', [-0.14, 0.16, 0.17]),
    r.pos('spine', [-0.11, 0.0, 0.18]),
    r.pos('pelvis', [-0.09, 0.06, 0.17]),
  ], 0.045, 0.016);
  r.ribbon('chest', 'hide', [
    r.pos('chest', [0.14, 0.16, 0.17]),
    r.pos('spine', [0.11, 0.0, 0.18]),
    r.pos('pelvis', [0.09, 0.06, 0.17]),
  ], 0.045, 0.016);

  // Bolted corroded brass corselet / breastplate & pressurized shoulder valves
  r.loft('chest', 'teal', [
    [pNeck[1] - 0.22, 0.275, 0.21, 0, pNeck[2] + 0.01],
    [pNeck[1] - 0.07, 0.235, 0.195, 0, pNeck[2] + 0.01],
    [pNeck[1] + 0.03, 0.195, 0.185, 0, pNeck[2]],
  ], 8, true, true, TINT_VERDIGRIS);
  r.prism('chest', 'brass', [0, pNeck[1] + 0.02, pNeck[2]], 0.205, 0.205, 0.042, 8);
  addCollarBolts(r, 'chest', [0, pNeck[1] - 0.14, pNeck[2] + 0.01], 0.26, 0.20, 8, 'brass', 0.022);

  // Twin pressurized shoulder valves & brass back air-manifold
  for (const sgn of [-1, 1]) {
    r.prism('chest', 'brass', [sgn * 0.25, pNeck[1] - 0.04, pNeck[2] - 0.02], 0.045, 0.038, 0.11, 6, [0, 0, -sgn * 0.55]);
    r.prism('chest', 'iron', [sgn * 0.30, pNeck[1] + 0.01, pNeck[2] - 0.02], 0.055, 0.055, 0.016, 6, [0, 0, -sgn * 0.55]);
  }
  r.prism('chest', 'brass', r.pos('chest', [0, 0.06, -0.22]), 0.11, 0.10, 0.30, 6);

  // Oversized corroded brass diving bell helmet on head
  r.loft('head', 'brass', [
    [pHead[1] - 0.14, 0.175, 0.175, pHead[0], pHead[2]],
    [pHead[1] - 0.02, 0.205, 0.205, pHead[0], pHead[2]],
    [pHead[1] + 0.11, 0.192, 0.192, pHead[0], pHead[2]],
    [pHead[1] + 0.20, 0.135, 0.135, pHead[0], pHead[2]],
    [pHead[1] + 0.24, 0.075, 0.075, pHead[0], pHead[2]],
  ], 8);
  // Verdigris dome band & top grille vent
  r.prism('head', 'teal', [pHead[0], pHead[1] + 0.13, pHead[2]], 0.188, 0.155, 0.085, 8, [0, 0, 0], TINT_VERDIGRIS);
  r.prism('head', 'brass', [pHead[0], pHead[1] + 0.23, pHead[2]], 0.082, 0.072, 0.038, 6);
  // Side ear-port grates
  for (const sgn of [-1, 1]) {
    r.prism('head', 'brass', [pHead[0] + sgn * 0.20, pHead[1] + 0.03, pHead[2]], 0.078, 0.072, 0.045, 6, [0, 0, Math.PI / 2]);
    r.prism('head', 'dark', [pHead[0] + sgn * 0.215, pHead[1] + 0.03, pHead[2]], 0.056, 0.056, 0.02, 6, [0, 0, Math.PI / 2]);
  }
  // Front circular bolted glass viewport (Weakpoint) + glistening wet eyes inside
  const wpPos = r.pos('weakpoint');
  r.prism('weakpoint', 'brass', [wpPos[0], wpPos[1], wpPos[2] - 0.01], 0.115, 0.105, 0.055, 8, [Math.PI / 2, 0, 0]);
  r.prism('weakpoint', 'glass', [wpPos[0], wpPos[1], wpPos[2] + 0.012], 0.088, 0.088, 0.02, 8, [Math.PI / 2, 0, 0]);
  // Cracked glass fracture lines
  r.box('weakpoint', 'dark', [wpPos[0] + 0.02, wpPos[1] - 0.02, wpPos[2] + 0.024], [0.09, 0.008, 0.006], [0, 0, 0.55]);
  r.box('weakpoint', 'dark', [wpPos[0] - 0.025, wpPos[1] + 0.025, wpPos[2] + 0.024], [0.07, 0.007, 0.006], [0, 0, -0.75]);
  // Glistening pale wet eyes behind the cracked viewport
  r.box('weakpoint', 'porcelain', [wpPos[0] - 0.034, wpPos[1] + 0.012, wpPos[2] + 0.022], [0.028, 0.020, 0.008]);
  r.box('weakpoint', 'porcelain', [wpPos[0] + 0.034, wpPos[1] + 0.012, wpPos[2] + 0.022], [0.028, 0.020, 0.008]);
  r.box('weakpoint', 'dark', [wpPos[0] - 0.034, wpPos[1] + 0.012, wpPos[2] + 0.027], [0.012, 0.012, 0.006]);
  r.box('weakpoint', 'dark', [wpPos[0] + 0.034, wpPos[1] + 0.012, wpPos[2] + 0.027], [0.012, 0.012, 0.006]);

  // Hulking canvas arms with iron wrist shackles
  for (const side of ['l', 'r']) {
    const sh = r.pos(`shoulder_${side}`);
    const ua = r.pos(`upper_arm_${side}`);
    const fa = r.pos(`forearm_${side}`);
    const ha = r.pos(`hand_${side}`);
    const wp = r.pos(`weapon_${side}`);

    r.limb(`shoulder_${side}`, 'linen', sh, ua, 0.115, 0.102, 6, TINT_CANVAS_SUIT);
    r.limb(`upper_arm_${side}`, 'linen', ua, fa, 0.095, 0.082, 6, TINT_CANVAS_SUIT);
    r.limb(`forearm_${side}`, 'linen', fa, ha, 0.078, 0.068, 6, TINT_CANVAS_SUIT);
    r.prism(`forearm_${side}`, 'iron', [ha[0] - (side === 'l' ? 0.03 : -0.03), ha[1], ha[2]], 0.074, 0.074, 0.055, 6, [0, 0, Math.PI / 2], TINT_RUST);
    r.limb(`hand_${side}`, 'linen', ha, wp, 0.055, 0.044, 5, TINT_DROWNED_SKIN);
  }

  // Chained anchor-hook club in weapon_r
  const wr = r.pos('weapon_r');
  const clubEnd = [wr[0] - 0.42, wr[1] - 0.48, wr[2] + 0.20];
  r.limb('weapon_r', 'iron', [wr[0] + 0.06, wr[1] + 0.08, wr[2] - 0.04], clubEnd, 0.028, 0.034, 6, TINT_RUST);
  // Heavy brass pressure-valve counterweight at anchor head
  r.prism('weapon_r', 'brass', clubEnd, 0.085, 0.072, 0.14, 6, [0.4, 0, 0.65]);
  // Twin curved iron anchor flukes / hooks
  r.horn('weapon_r', 'iron', clubEnd, [-0.5, -0.7, 0.5], 0.30, 0.028, 1.45, 4, 5, TINT_RUST);
  r.horn('weapon_r', 'iron', clubEnd, [0.5, -0.7, 0.5], 0.26, 0.024, 1.35, 4, 5, TINT_RUST);
  // Hanging iron chains from both wrist shackles
  addChain(r, 'weapon_r', [
    [wr[0], wr[1] - 0.04, wr[2]],
    [wr[0] - 0.06, wr[1] - 0.22, wr[2] + 0.04],
    [wr[0] - 0.04, wr[1] - 0.40, wr[2] + 0.06],
  ], 0.014);
  const wl = r.pos('weapon_l');
  addChain(r, 'weapon_l', [
    [wl[0], wl[1] - 0.04, wl[2]],
    [wl[0] + 0.05, wl[1] - 0.22, wl[2] + 0.05],
    [wl[0] + 0.02, wl[1] - 0.42, wr[2] + 0.08],
    [wl[0] - 0.02, wl[1] - 0.58, wr[2] + 0.06],
  ], 0.014);

  // Heavy canvas legs, knee pads, iron ankle shackles & lead-weighted diving boots
  for (const side of ['l', 'r']) {
    const th = r.pos(`thigh_${side}`);
    const kn = r.pos(`shin_${side}`);
    const ft = r.pos(`foot_${side}`);
    r.limb(`thigh_${side}`, 'linen', th, kn, 0.125, 0.102, 6, TINT_CANVAS_SUIT);
    r.box(`shin_${side}`, 'hide', [kn[0], kn[1], kn[2] + 0.08], [0.12, 0.13, 0.05]);
    r.limb(`shin_${side}`, 'linen', kn, ft, 0.098, 0.082, 6, TINT_CANVAS_SUIT);
    r.prism(`shin_${side}`, 'iron', [ft[0], ft[1] + 0.10, ft[2]], 0.092, 0.092, 0.06, 6, [0, 0, 0], TINT_RUST);
    r.box(`foot_${side}`, 'iron', [ft[0], ft[1] * 0.55, ft[2] + 0.05], [0.145, 0.10, 0.29], [0, 0, 0], TINT_RUST);
    r.box(`foot_${side}`, 'brass', [ft[0], ft[1] * 0.5, ft[2] + 0.17], [0.135, 0.085, 0.06]);
  }

  return r.build();
}

// ============================================================================
// 5. The Cistern Matriarch (Boss — ~2.25 m body + valve-crown ~2.52 m)
// ============================================================================
function buildCisternMatriarch() {
  const r = createHumanoidRig({
    name: 'cistern_matriarch',
    height: 2.25,
    legLength: 1.08,
    hipWidth: 0.13,
    shoulderWidth: 0.24,
    shoulderY: 1.78,
    upperArmLength: 0.37,
    forearmLength: 0.35,
    handLength: 0.14,
    torsoHunch: 0.02,
    neckY: 1.88,
    headY: 2.02,
    weakpointParent: 'spine',
    weakpointOffset: [0, 0.02, 0.18],
  });

  const pPelvis = r.pos('pelvis');
  const pSpine = r.pos('spine');
  const pChest = r.pos('chest');
  const pNeck = r.pos('neck');
  const pHead = r.pos('head');

  // Gaunt shrouded upper torso & flaring floor-length burial shroud skirt
  r.loft('pelvis', 'linen', [
    [0.06, 0.34, 0.25, 0, 0],
    [pPelvis[1] * 0.45, 0.27, 0.21, 0, 0],
    [pPelvis[1] - 0.06, 0.21, 0.18, 0, 0.02],
    [pPelvis[1] + 0.10, 0.18, 0.15, 0, 0.02],
  ], 8, false, true, TINT_WET_LINEN);
  // Tattered oxblood-stained vertical shroud strips over the skirt
  r.veil('pelvis', 'oxblood', r.pos('pelvis', [0, 0.02, 0.17]), 0.18, 0.26, 0.88, 0.03);
  r.veil('pelvis', 'oxblood', r.pos('pelvis', [0, 0.02, -0.17]), 0.22, 0.32, 0.92, 0.04);

  // Gaunt spine & ribcage wrapped in criss-crossed surgical shroud bandages
  r.loft('spine', 'linen', [
    [pSpine[1] - 0.10, 0.17, 0.14, 0, pSpine[2]],
    [pChest[1] - 0.04, 0.17, 0.135, 0, pChest[2]],
  ], 6, true, true, TINT_WET_LINEN);
  r.loft('chest', 'linen', [
    [pChest[1] - 0.04, 0.17, 0.135, 0, pChest[2]],
    [pChest[1] + 0.16, 0.215, 0.14, 0, pChest[2]],
    [pNeck[1], 0.10, 0.085, 0, pNeck[2]],
  ], 6, true, true, TINT_WET_LINEN);

  // Criss-crossed oxblood-stained shroud bindings across chest & waist
  r.ribbon('chest', 'oxblood', [
    r.pos('chest', [-0.20, 0.14, 0.11]),
    r.pos('chest', [0.0, 0.04, 0.155]),
    r.pos('spine', [0.16, -0.02, 0.14]),
  ], 0.055, 0.015);
  r.ribbon('chest', 'oxblood', [
    r.pos('chest', [0.20, 0.14, 0.11]),
    r.pos('chest', [0.0, 0.04, 0.155]),
    r.pos('spine', [-0.16, -0.02, 0.14]),
  ], 0.055, 0.015);

  // SWOLLEN TRANSLUCENT BACKLIT ABDOMEN WEAKPOINT (membrane + teal/ember core + glass-and-bone ribs)
  const wp = r.pos('weakpoint');
  // Swollen translucent membrane sac
  r.loft('weakpoint', 'membrane', [
    [wp[1] - 0.22, 0.09, 0.07, wp[0], wp[2] - 0.02],
    [wp[1] - 0.11, 0.20, 0.16, wp[0], wp[2] + 0.03],
    [wp[1] + 0.02, 0.23, 0.18, wp[0], wp[2] + 0.05],
    [wp[1] + 0.14, 0.18, 0.14, wp[0], wp[2] + 0.02],
    [wp[1] + 0.22, 0.09, 0.07, wp[0], wp[2] - 0.02],
  ], 8, true, true, TINT_BILE_GLOW);
  // Inner glowing teal/ember fluid highlight core peeking along front facets
  r.prism('weakpoint', 'ember', [wp[0], wp[1] + 0.01, wp[2] + 0.11], 0.125, 0.105, 0.19, 6, [0, 0, 0], TINT_BILE_GLOW);
  // Curved glass-and-bone ribs bracing the translucent sac
  r.cage('weakpoint', 'glass', [wp[0], wp[1], wp[2] + 0.02], 0.24, 0.21, 0.19, 6, 0.013);
  // Bone suture frame bordering the abdomen opening
  for (let i = -2; i <= 2; i++) {
    r.box('weakpoint', 'bone', [wp[0] + i * 0.075, wp[1] + 0.21, wp[2] + 0.04], [0.014, 0.045, 0.014], [0.3, 0, i * 0.18]);
    r.box('weakpoint', 'bone', [wp[0] + i * 0.075, wp[1] - 0.20, wp[2] + 0.04], [0.014, 0.045, 0.014], [-0.3, 0, -i * 0.18]);
  }

  // Gaunt shrouded neck & pale corpse head with draped linen wimple
  r.limb('neck', 'linen', [0, pNeck[1] - 0.03, pNeck[2]], [0, pHead[1] - 0.06, pHead[2]], 0.052, 0.046, 6, TINT_DROWNED_SKIN);
  r.loft('head', 'linen', [
    [pHead[1] - 0.10, 0.075, 0.09, pHead[0], pHead[2]],
    [pHead[1] + 0.01, 0.096, 0.112, pHead[0], pHead[2]],
    [pHead[1] + 0.125, 0.090, 0.10, pHead[0], pHead[2]],
    [pHead[1] + 0.175, 0.050, 0.056, pHead[0], pHead[2]],
  ], 6, true, true, TINT_PALE_FACE);
  // Draped shroud wimple hanging down sides of head & neck
  r.veil('head', 'linen', [pHead[0], pHead[1] + 0.14, pHead[2] - 0.06], 0.19, 0.28, 0.42, 0.06, TINT_WET_LINEN);
  r.box('head', 'dark', [pHead[0] - 0.030, pHead[1] + 0.02, pHead[2] + 0.102], [0.025, 0.016, 0.016]);
  r.box('head', 'dark', [pHead[0] + 0.030, pHead[1] + 0.02, pHead[2] + 0.102], [0.025, 0.016, 0.016]);
  r.box('head', 'tissue', [pHead[0], pHead[1] - 0.045, pHead[2] + 0.092], [0.040, 0.022, 0.016]);

  // TARNISHED BRASS VALVE-CROWN & PRESSURE-GAUGE COLLAR (matching hero_boss.png & lineup.png)
  // Crown band bolted to skull
  r.prism('head', 'brass', [pHead[0], pHead[1] + 0.13, pHead[2]], 0.105, 0.105, 0.042, 8);
  // Central tall brass valve stem & spoked valve wheel at apex
  r.prism('head', 'brass', [pHead[0], pHead[1] + 0.25, pHead[2]], 0.032, 0.024, 0.20, 6);
  r.prism('head', 'brass', [pHead[0], pHead[1] + 0.35, pHead[2]], 0.068, 0.068, 0.018, 6);
  // Twin flanking angled pressure-gauge dials (brass bezel + porcelain face + dark needle)
  for (const sgn of [-1, 1]) {
    const gx = pHead[0] + sgn * 0.135;
    const gy = pHead[1] + 0.25;
    const gz = pHead[2] + 0.02;
    r.limb('head', 'brass', [pHead[0] + sgn * 0.06, pHead[1] + 0.15, pHead[2]], [gx, gy, gz], 0.018, 0.015, 5);
    r.prism('head', 'brass', [gx, gy, gz], 0.062, 0.062, 0.028, 8, [Math.PI / 2, 0, 0]);
    r.prism('head', 'porcelain', [gx, gy, gz + 0.014], 0.048, 0.048, 0.008, 8, [Math.PI / 2, 0, 0]);
    r.box('head', 'dark', [gx + sgn * 0.01, gy + 0.01, gz + 0.020], [0.036, 0.007, 0.006], [0, 0, sgn * 0.65]);

    // Curved temple-to-shoulder brass pressure pipes & shoulder exhaust valves
    const tx = pHead[0] + sgn * 0.10;
    const ty = pHead[1] + 0.08;
    const elbow = [pHead[0] + sgn * 0.21, pHead[1] + 0.06, pHead[2] - 0.02];
    const shVal = [sgn * 0.22, pNeck[1] - 0.03, pNeck[2] - 0.03];
    r.limb('head', 'brass', [tx, ty, pHead[2]], elbow, 0.020, 0.020, 5);
    r.limb('chest', 'teal', elbow, shVal, 0.020, 0.022, 5, TINT_VERDIGRIS);
    r.prism('chest', 'brass', [sgn * 0.24, pNeck[1] + 0.02, pNeck[2] - 0.04], 0.038, 0.048, 0.11, 6, [0, 0, -sgn * 0.45]);
  }

  // Elongated gaunt shrouded arms + twin curved surgical dredging hooks
  for (const side of ['l', 'r']) {
    const sgn = side === 'l' ? 1 : -1;
    const sh = r.pos(`shoulder_${side}`);
    const ua = r.pos(`upper_arm_${side}`);
    const fa = r.pos(`forearm_${side}`);
    const ha = r.pos(`hand_${side}`);
    const wp = r.pos(`weapon_${side}`);

    r.limb(`shoulder_${side}`, 'linen', sh, ua, 0.072, 0.060, 6, TINT_WET_LINEN);
    r.limb(`upper_arm_${side}`, 'linen', ua, fa, 0.056, 0.045, 6, TINT_DROWNED_SKIN);
    r.limb(`forearm_${side}`, 'linen', fa, ha, 0.044, 0.034, 6, TINT_DROWNED_SKIN);
    r.limb(`hand_${side}`, 'linen', ha, wp, 0.034, 0.024, 5, TINT_DROWNED_SKIN);
    // Bandage wrappings & trailing wet shroud ribbons from forearms
    r.prism(`forearm_${side}`, 'oxblood', [(fa[0] + ha[0]) * 0.5, fa[1], fa[2]], 0.048, 0.042, 0.14, 6, [0, 0, Math.PI / 2]);
    r.ribbon(`forearm_${side}`, 'linen', [
      [fa[0] + sgn * 0.12, fa[1] - 0.03, fa[2]],
      [fa[0] + sgn * 0.14, fa[1] - 0.24, fa[2] - 0.02],
      [fa[0] + sgn * 0.12, fa[1] - 0.42, fa[2] - 0.04],
    ], 0.045, 0.01, TINT_WET_LINEN);

    // Curved brass-and-bone surgical dredging hook extending from each hand
    r.limb(`weapon_${side}`, 'brass', wp, [wp[0] + sgn * 0.24, wp[1], wp[2] + 0.04], 0.018, 0.015, 5);
    r.horn(`weapon_${side}`, 'bone', [wp[0] + sgn * 0.22, wp[1], wp[2] + 0.04], [sgn * 0.55, -0.35, 0.75], 0.34, 0.020, 1.45, 5, 5);
    r.horn(`weapon_${side}`, 'brass', [wp[0] + sgn * 0.14, wp[1], wp[2] + 0.02], [sgn * 0.3, 0.5, 0.7], 0.14, 0.012, 0.8, 3, 4);
  }

  // Gaunt wrapped legs inside shroud skirt
  for (const side of ['l', 'r']) {
    const th = r.pos(`thigh_${side}`);
    const kn = r.pos(`shin_${side}`);
    const ft = r.pos(`foot_${side}`);
    r.limb(`thigh_${side}`, 'linen', th, kn, 0.075, 0.055, 6, TINT_DROWNED_SKIN);
    r.limb(`shin_${side}`, 'linen', kn, ft, 0.052, 0.040, 6, TINT_WET_LINEN);
    r.box(`foot_${side}`, 'dark', [ft[0], ft[1] * 0.5, ft[2] + 0.04], [0.095, 0.065, 0.22]);
  }

  return r.build();
}

// ============================================================================
// Build & Export all 5 Cistern Drowned Enemies
// ============================================================================
const ROSTER = [
  { slug: 'shroud_bound_drifter', build: buildShroudBoundDrifter, opts: { style: 'skirmisher', hunch: 0.24 } },
  { slug: 'phial_lung_spitter',   build: buildPhialLungSpitter,   opts: { style: 'ranged',     hunch: 0.18 } },
  { slug: 'gaff_hook_dredger',    build: buildGaffHookDredger,    opts: { style: 'duelist',    hunch: 0.08 } },
  { slug: 'brass_helm_diver',     build: buildBrassHelmDiver,     opts: { style: 'brute',      hunch: 0.14 } },
  { slug: 'cistern_matriarch',    build: buildCisternMatriarch,   opts: { style: 'boss',       hunch: 0.05 } },
];

for (const entry of ROSTER) {
  const built = entry.build();
  const res = await exportEnemyPair(built, OUT_DIR, entry.slug, entry.opts);
  console.log(
    `[05_cistern_drowned] ${entry.slug}: ${built.triangles} tris, ` +
    `bounds=${built.bounds.size.map((v) => v.toFixed(2)).join('x')}m -> ${res.glbPath}`
  );
}
