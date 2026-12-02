#!/usr/bin/env node
// Generates all 5 Sanatorium Choir PSX/Saturn humanoid enemy models (.glb + .md3 + animations.json)
// into prototypes/enemy_rosters/01_sanatorium_choir/models/.

import { fileURLToPath } from 'node:url';
import { dirname, join } from 'node:path';
import { createHumanoidRig, exportEnemyPair, MATERIALS } from '../shared/psx_kit.mjs';

const __dirname = dirname(fileURLToPath(import.meta.url));
const OUT_DIR = join(__dirname, 'models');

// Helper: add a small candle (wax column + glowing ember flame) on top of a point
function addCandle(r, joint, base, height = 0.14, radius = 0.017) {
  const [x, y, z] = base;
  r.prism(joint, 'brass', [x, y + 0.01, z], radius * 1.6, radius * 1.2, 0.02, 6);
  r.prism(joint, 'wax', [x, y + 0.02 + height * 0.5, z], radius * 1.05, radius * 0.88, height, 5);
  // Dripping tallow lip
  r.box(joint, 'wax', [x + radius * 0.8, y + 0.02 + height * 0.65, z], [radius * 0.5, height * 0.4, radius * 0.5]);
  // Faceted ember flame
  r.prism(joint, 'ember', [x, y + 0.02 + height + 0.032, z], radius * 0.72, 0.002, 0.068, 4);
}

// Helper: add suture stitch ticks along a line from p0 to p1
function addSutures(r, joint, p0, p1, count = 6, tickLen = 0.022, normalDir = [0, 0, 1]) {
  const dx = p1[0] - p0[0], dy = p1[1] - p0[1], dz = p1[2] - p0[2];
  const len = Math.hypot(dx, dy, dz) || 1;
  // Cross direction perpendicular to line and normalDir
  const tx = dx / len, ty = dy / len, tz = dz / len;
  const nx = normalDir[0], ny = normalDir[1], nz = normalDir[2];
  let cx = ty * nz - tz * ny;
  let cy = tz * nx - tx * nz;
  let cz = tx * ny - ty * nx;
  const cl = Math.hypot(cx, cy, cz) || 1;
  cx /= cl; cy /= cl; cz /= cl;

  for (let i = 0; i < count; i++) {
    const t = (i + 0.5) / count;
    const mx = p0[0] + dx * t;
    const my = p0[1] + dy * t;
    const mz = p0[2] + dz * t;
    const a = [mx - cx * tickLen * 0.5, my - cy * tickLen * 0.5, mz - cz * tickLen * 0.5];
    const b = [mx + cx * tickLen * 0.5, my + cy * tickLen * 0.5, mz + cz * tickLen * 0.5];
    r.limb(joint, 'dark', a, b, 0.0045, 0.0045, 4);
  }
}

// ---------------------------------------------------------------------------
// 1. Suture-Veiled Orderly (Skirmisher)
// ---------------------------------------------------------------------------
function buildSutureVeiledOrderly() {
  const r = createHumanoidRig({
    name: 'suture_veiled_orderly',
    height: 1.72,
    legLength: 0.84,
    hipWidth: 0.105,
    shoulderWidth: 0.195,
    shoulderY: 1.36,
    upperArmLength: 0.27,
    forearmLength: 0.26,
    handLength: 0.10,
    torsoHunch: 0.048,
    neckY: 1.44,
    headY: 1.54,
    weakpointParent: 'neck',
    weakpointOffset: [0, 0.02, -0.04],
  });

  // Base clinical teal smock & gaunt limbs
  r.addHumanoidBase({
    coat: 'teal',
    skin: 'linen',
    trim: 'teal',
    boot: 'dark',
    bulk: 0.88,
    includeHead: false,
  });

  const pPelvis = r.pos('pelvis');
  const pChest = r.pos('chest');
  const pNeck = r.pos('neck');
  const pHead = r.pos('head');

  // Bandage-wrapped faceless hood (gauze sack pulled taut)
  r.loft('head', 'linen', [
    [pHead[1] - 0.10, 0.082, 0.088, pHead[0], pHead[2]],
    [pHead[1] - 0.02, 0.098, 0.112, pHead[0], pHead[2] + 0.012],
    [pHead[1] + 0.08, 0.102, 0.114, pHead[0], pHead[2] + 0.006],
    [pHead[1] + 0.16, 0.082, 0.090, pHead[0], pHead[2] - 0.004],
    [pHead[1] + 0.19, 0.038, 0.042, pHead[0], pHead[2] - 0.006],
  ], 7);
  // Subtle blood-soaked gauze band on right temple
  r.box('head', 'oxblood', [pHead[0] - 0.045, pHead[1] + 0.04, pHead[2] + 0.085], [0.065, 0.055, 0.035], [0, -0.35, 0.2]);
  // Diagonal black surgical suture seam across the blindfolded face (matching lineup.png)
  const sTop = [pHead[0] + 0.055, pHead[1] + 0.135, pHead[2] + 0.095];
  const sBot = [pHead[0] - 0.055, pHead[1] - 0.045, pHead[2] + 0.102];
  r.limb('head', 'dark', sTop, sBot, 0.0055, 0.0055, 4);
  addSutures(r, 'head', sTop, sBot, 8, 0.034, [0, 0, 1]);
  // Crown suture seam
  addSutures(r, 'head',
    [pHead[0] - 0.05, pHead[1] + 0.175, pHead[2] + 0.04],
    [pHead[0] + 0.05, pHead[1] + 0.175, pHead[2] + 0.04],
    5, 0.028, [0, 1, 0]);

  // Exposed sutured nape / collar weakpoint seam
  r.prism('neck', 'tissue', [pNeck[0], pNeck[1] + 0.01, pNeck[2] - 0.025], 0.058, 0.052, 0.075, 6);
  r.loft('neck', 'linen', [
    [pNeck[1] - 0.05, 0.115, 0.105, pNeck[0], pNeck[2]],
    [pNeck[1] + 0.01, 0.086, 0.082, pNeck[0], pNeck[2]],
  ], 6);

  // Stiff oxblood surgical apron (chest bib + continuous waist bridge + skirt)
  r.box('chest', 'oxblood', [pChest[0], pChest[1] + 0.04, pChest[2] + 0.112], [0.24, 0.27, 0.04], [0.06, 0, 0]);
  r.box('spine', 'oxblood', [0, (pPelvis[1] + pChest[1]) * 0.5, pChest[2] + 0.105], [0.23, 0.20, 0.04]);
  // Apron shoulder straps
  for (const sx of [-1, 1]) {
    r.limb('chest', 'oxblood',
      [sx * 0.095, pChest[1] + 0.15, pChest[2] + 0.105],
      [sx * 0.095, pNeck[1] + 0.02, pNeck[2] + 0.01],
      0.018, 0.016, 4);
    r.limb('chest', 'oxblood',
      [sx * 0.095, pNeck[1] + 0.02, pNeck[2] + 0.01],
      [sx * 0.085, pChest[1] + 0.08, pChest[2] - 0.10],
      0.016, 0.016, 4);
  }
  // Waist belt & apron skirt (jagged ward hem)
  r.loft('pelvis', 'oxblood', [
    [pPelvis[1] - 0.44, 0.21, 0.155, 0, 0.02],
    [pPelvis[1] - 0.22, 0.185, 0.140, 0, 0.015],
    [pPelvis[1] + 0.04, 0.160, 0.125, 0, 0.01],
  ], 6, false, true);
  // Leather belt + surgical sheath on right hip
  r.loft('pelvis', 'dark', [
    [pPelvis[1] + 0.02, 0.168, 0.132, 0, 0.01],
    [pPelvis[1] + 0.07, 0.168, 0.132, 0, 0.01],
  ], 6);
  r.box('pelvis', 'hide', [-0.14, pPelvis[1] - 0.12, 0.08], [0.055, 0.16, 0.045], [0, 0.2, 0.12]);
  r.box('pelvis', 'brass', [0, pPelvis[1] + 0.045, 0.138], [0.045, 0.04, 0.018]);

  // Rolled sleeve cuffs + stitched exposed forearms
  for (const side of ['l', 'r']) {
    const sgn = side === 'l' ? 1 : -1;
    const fa = r.pos(`forearm_${side}`);
    const ha = r.pos(`hand_${side}`);
    // Rolled teal sleeve cuff at elbow
    r.prism(`forearm_${side}`, 'teal', [fa[0] + sgn * 0.04, fa[1], fa[2]], 0.056, 0.054, 0.06, 6, [0, 0, Math.PI / 2]);
    // Exposed stitched hide forearm
    r.limb(`forearm_${side}`, 'hide', [fa[0] + sgn * 0.05, fa[1], fa[2]], ha, 0.044, 0.034, 6);
    // Forearm sutures
    addSutures(r, `forearm_${side}`,
      [fa[0] + sgn * 0.07, fa[1] + 0.038, fa[2] + 0.015],
      [ha[0] - sgn * 0.03, ha[1] + 0.030, ha[2] + 0.015],
      4, 0.020, [0, 1, 0]);
  }

  // Clutching pale fingers on left hand
  const wpL = r.pos('weapon_l');
  for (let i = -1; i <= 1; i++) {
    r.limb('hand_l', 'linen',
      [wpL[0] - 0.02, wpL[1] + i * 0.016, wpL[2] + 0.01],
      [wpL[0] + 0.055, wpL[1] + i * 0.022 - 0.02, wpL[2] + 0.035],
      0.009, 0.004, 4);
  }

  // Rusted surgical scalpel / bone-knife in right hand (weapon_r)
  const wpR = r.pos('weapon_r');
  // Grip handle along -X / downward-forward
  r.limb('weapon_r', 'wood',
    [wpR[0] + 0.05, wpR[1] + 0.01, wpR[2] - 0.02],
    [wpR[0] - 0.09, wpR[1] - 0.02, wpR[2] + 0.03],
    0.018, 0.015, 5);
  // Brass bolster / finger guard
  r.box('weapon_r', 'brass', [wpR[0] - 0.095, wpR[1] - 0.02, wpR[2] + 0.035], [0.024, 0.055, 0.026]);
  // Chiseled rusted iron surgical blade pointing outward-forward
  r.blade('weapon_r', 'iron',
    [wpR[0] - 0.10, wpR[1] - 0.02, wpR[2] + 0.04],
    [wpR[0] - 0.44, wpR[1] - 0.09, wpR[2] + 0.18],
    0.052, 0.012, 0.08);
  // Blood-stained edge accent
  r.blade('weapon_r', 'oxblood',
    [wpR[0] - 0.24, wpR[1] - 0.05, wpR[2] + 0.10],
    [wpR[0] - 0.44, wpR[1] - 0.09, wpR[2] + 0.18],
    0.034, 0.014, 0.06);

  return r.build();
}

// ---------------------------------------------------------------------------
// 2. Tracheotomy Cantor (Ranged / Sonic Volley)
// ---------------------------------------------------------------------------
function buildTracheotomyCantor() {
  const r = createHumanoidRig({
    name: 'tracheotomy_cantor',
    height: 1.88,
    legLength: 0.92,
    hipWidth: 0.105,
    shoulderWidth: 0.20,
    shoulderY: 1.50,
    upperArmLength: 0.29,
    forearmLength: 0.28,
    handLength: 0.11,
    torsoHunch: -0.01,
    neckY: 1.58,
    headY: 1.71,
    weakpointParent: 'neck',
    weakpointOffset: [0, 0.02, 0.065],
  });

  // Base stained clinical/liturgical cassock
  r.addHumanoidBase({
    coat: 'linen',
    skin: 'porcelain',
    trim: 'oxblood',
    boot: 'dark',
    bulk: 0.85,
    includeHead: false,
  });

  const pPelvis = r.pos('pelvis');
  const pChest = r.pos('chest');
  const pNeck = r.pos('neck');
  const pHead = r.pos('head');

  // Floor-length liturgical cassock skirt (hiding lower legs, matching lineup.png)
  r.loft('pelvis', 'linen', [
    [0.05, 0.27, 0.21, 0, 0.01],
    [0.42, 0.22, 0.17, 0, 0.01],
    [pPelvis[1] - 0.05, 0.175, 0.135, 0, 0.005],
    [pPelvis[1] + 0.12, 0.155, 0.120, 0, 0.0],
  ], 7, false, true);

  // Bloodstain blotches on cassock chest & lower hem
  r.box('chest', 'oxblood', [0, pChest[1] + 0.02, pChest[2] + 0.118], [0.16, 0.20, 0.022], [0, 0, 0.12]);
  r.box('pelvis', 'oxblood', [-0.05, 0.34, 0.19], [0.12, 0.22, 0.024], [0.08, -0.2, 0.08]);

  // Liturgical stole panels hanging symmetrically down front
  for (const sx of [-1, 1]) {
    r.veil('chest', 'linen', [sx * 0.095, pNeck[1] - 0.03, pChest[2] + 0.11], 0.085, 0.095, 0.54, 0.028);
    // Brass liturgical trim border on stole
    r.box('chest', 'brass', [sx * 0.095, pChest[1] - 0.04, pChest[2] + 0.134], [0.018, 0.42, 0.012]);
  }
  // Waist cincture cord & hanging tassels
  r.loft('pelvis', 'dark', [
    [pPelvis[1] + 0.06, 0.172, 0.135, 0, 0.005],
    [pPelvis[1] + 0.11, 0.172, 0.135, 0, 0.005],
  ], 7);
  r.limb('pelvis', 'dark', [-0.03, pPelvis[1] + 0.06, 0.14], [-0.05, pPelvis[1] - 0.32, 0.17], 0.012, 0.010, 4);
  r.limb('pelvis', 'dark', [0.03, pPelvis[1] + 0.06, 0.14], [0.05, pPelvis[1] - 0.28, 0.17], 0.012, 0.010, 4);

  // Flared wide liturgical shoulder mantle
  r.loft('chest', 'linen', [
    [pChest[1] + 0.02, 0.25, 0.17, 0, pChest[2]],
    [pChest[1] + 0.14, 0.23, 0.155, 0, pChest[2]],
    [pNeck[1] - 0.01, 0.13, 0.11, 0, pNeck[2]],
  ], 7);

  // Exposed damp flayed throat / windpipe cavity (Weakpoint!)
  r.prism('neck', 'tissue', [pNeck[0], pNeck[1] + 0.04, pNeck[2] + 0.025], 0.064, 0.056, 0.12, 6);
  r.prism('weakpoint', 'membrane', [pNeck[0], pNeck[1] + 0.03, pNeck[2] + 0.062], 0.034, 0.030, 0.065, 5);
  // Brass tracheal clamp collar around open windpipe
  r.prism('neck', 'brass', [pNeck[0], pNeck[1] + 0.01, pNeck[2] + 0.02], 0.078, 0.078, 0.024, 7);

  // Tarnished brass laryngoscope / tracheal resonator horn jutting asymmetrically to the right (-X, +Y, +Z)
  const hBase = [pNeck[0] - 0.02, pNeck[1] + 0.04, pNeck[2] + 0.055];
  const hMid = [pNeck[0] - 0.14, pNeck[1] + 0.12, pNeck[2] + 0.075];
  const hBellBase = [pNeck[0] - 0.24, pNeck[1] + 0.20, pNeck[2] + 0.095];
  r.limb('neck', 'brass', hBase, hMid, 0.022, 0.034, 6);
  r.limb('neck', 'brass', hMid, hBellBase, 0.034, 0.088, 7);
  // Dark interior throat of the acoustic horn
  r.limb('neck', 'dark',
    [hBellBase[0] + 0.025, hBellBase[1] - 0.02, hBellBase[2] - 0.005],
    [hBellBase[0] - 0.01, hBellBase[1] + 0.008, hBellBase[2] + 0.005],
    0.055, 0.074, 7);
  // Brass acoustic support strut from collar to horn
  r.limb('neck', 'brass', [pNeck[0] - 0.07, pNeck[1] + 0.01, pNeck[2] + 0.03], hMid, 0.010, 0.010, 4);

  // Pale upturned gaunt chanting head
  r.loft('head', 'porcelain', [
    [pHead[1] - 0.08, 0.062, 0.076, pHead[0], pHead[2] + 0.01],
    [pHead[1] + 0.01, 0.078, 0.096, pHead[0], pHead[2] + 0.005],
    [pHead[1] + 0.11, 0.082, 0.098, pHead[0], pHead[2] - 0.005],
    [pHead[1] + 0.16, 0.048, 0.056, pHead[0], pHead[2] - 0.01],
  ], 6);
  // Sunken dark eyes & chanting open mouth
  r.box('head', 'dark', [pHead[0] - 0.030, pHead[1] + 0.035, pHead[2] + 0.088], [0.024, 0.018, 0.018]);
  r.box('head', 'dark', [pHead[0] + 0.030, pHead[1] + 0.035, pHead[2] + 0.088], [0.024, 0.018, 0.018]);
  r.box('jaw', 'dark', [pHead[0], pHead[1] - 0.042, pHead[2] + 0.082], [0.036, 0.034, 0.024]);

  // Surgical bell-tube / acoustic chime rod in right hand (weapon_r)
  const wpR = r.pos('weapon_r');
  r.limb('weapon_r', 'brass',
    [wpR[0], wpR[1] - 0.34, wpR[2]],
    [wpR[0], wpR[1] + 0.36, wpR[2]],
    0.016, 0.018, 6);
  // Flared acoustic bell-tube emitter at top
  r.bell('weapon_r', 'brass', [wpR[0], wpR[1] + 0.32, wpR[2]], 0.078, 0.024, 0.16, 7);
  // Resonator phial mounted on the tube
  r.phial('weapon_r', 'glass', [wpR[0] - 0.055, wpR[1] + 0.14, wpR[2] + 0.02], 0.026, 0.10, [0, 0, 0.15], 'teal');

  return r.build();
}

// ---------------------------------------------------------------------------
// 3. Speculum Duelist (Melee Guard / Counter)
// ---------------------------------------------------------------------------
function buildSpeculumDuelist() {
  const r = createHumanoidRig({
    name: 'speculum_duelist',
    height: 1.92,
    legLength: 0.94,
    hipWidth: 0.11,
    shoulderWidth: 0.215,
    shoulderY: 1.52,
    upperArmLength: 0.30,
    forearmLength: 0.28,
    handLength: 0.10,
    torsoHunch: 0.025,
    neckY: 1.60,
    headY: 1.72,
    weakpointParent: 'chest',
    weakpointOffset: [0.09, 0.11, 0.09],
  });

  // Base exposed bruised tissue/hide limbs & oxblood wrap
  r.addHumanoidBase({
    coat: 'oxblood',
    skin: 'hide',
    trim: 'hide',
    boot: 'linen',
    bulk: 0.90,
    includeHead: false,
  });

  const pPelvis = r.pos('pelvis');
  const pChest = r.pos('chest');
  const pNeck = r.pos('neck');
  const pHead = r.pos('head');

  // Tightly bandaged head with one wet unblinking eye glaring through
  r.loft('head', 'linen', [
    [pHead[1] - 0.09, 0.074, 0.086, pHead[0], pHead[2]],
    [pHead[1] + 0.01, 0.092, 0.108, pHead[0], pHead[2] + 0.008],
    [pHead[1] + 0.11, 0.090, 0.104, pHead[0], pHead[2] + 0.002],
    [pHead[1] + 0.17, 0.052, 0.060, pHead[0], pHead[2] - 0.004],
  ], 7);
  // Blood-stained gauze wrap across upper left brow
  r.box('head', 'oxblood', [pHead[0] + 0.042, pHead[1] + 0.08, pHead[2] + 0.072], [0.068, 0.058, 0.055], [0.1, 0.35, -0.25]);
  // Diagonal brow suture
  addSutures(r, 'head',
    [pHead[0] - 0.06, pHead[1] + 0.07, pHead[2] + 0.095],
    [pHead[0] + 0.05, pHead[1] - 0.02, pHead[2] + 0.100],
    6, 0.026, [0, 0, 1]);
  // Exposed glaring wet eye on left side
  r.box('head', 'tissue', [pHead[0] + 0.032, pHead[1] + 0.025, pHead[2] + 0.098], [0.038, 0.028, 0.016]);
  r.box('head', 'porcelain', [pHead[0] + 0.032, pHead[1] + 0.025, pHead[2] + 0.106], [0.026, 0.018, 0.010]);
  r.box('head', 'dark', [pHead[0] + 0.032, pHead[1] + 0.025, pHead[2] + 0.112], [0.011, 0.011, 0.008]);

  // Bandaged neck wrap
  r.prism('neck', 'linen', [pNeck[0], pNeck[1] + 0.01, pNeck[2]], 0.068, 0.062, 0.095, 6);

  // Exposed bruised collarbone / shoulder weakpoint tissue
  r.box('weakpoint', 'tissue', r.pos('weakpoint'), [0.10, 0.075, 0.045], [0, 0.2, -0.2]);

  // Crossed clinical leather straps & brass buckles across chest and waist
  r.limb('chest', 'dark',
    [-0.17, pChest[1] + 0.15, pChest[2] + 0.11],
    [0.15, pPelvis[1] + 0.06, pPelvis[2] + 0.11],
    0.019, 0.019, 4);
  r.limb('chest', 'dark',
    [0.17, pChest[1] + 0.15, pChest[2] + 0.11],
    [-0.15, pPelvis[1] + 0.06, pPelvis[2] + 0.11],
    0.019, 0.019, 4);
  r.box('chest', 'brass', [0, pChest[1] + 0.02, pChest[2] + 0.125], [0.042, 0.042, 0.02]);

  // Asymmetric jagged-hem oxblood surgical wrap skirt (split to show bandaged thighs)
  r.veil('pelvis', 'oxblood', [-0.05, pPelvis[1] + 0.04, pPelvis[2] + 0.08], 0.24, 0.30, 0.56, 0.05);
  r.veil('pelvis', 'oxblood', [0.02, pPelvis[1] + 0.04, pPelvis[2] - 0.08], 0.26, 0.34, 0.52, 0.05);
  // Waist clinical strap belt + surgical clamp
  r.loft('pelvis', 'hide', [
    [pPelvis[1] + 0.01, 0.162, 0.122, 0, 0.005],
    [pPelvis[1] + 0.08, 0.162, 0.122, 0, 0.005],
  ], 6);
  r.box('pelvis', 'brass', [-0.11, pPelvis[1] + 0.045, 0.122], [0.042, 0.036, 0.018]);

  // Bandage-wrapped forearms + brass surgical wrist cuffs
  for (const side of ['l', 'r']) {
    const sgn = side === 'l' ? 1 : -1;
    const ua = r.pos(`upper_arm_${side}`);
    const fa = r.pos(`forearm_${side}`);
    const ha = r.pos(`hand_${side}`);
    // Bare muscular bruised upper arms (overriding coat sleeves)
    r.limb(`upper_arm_${side}`, 'hide', ua, fa, 0.060, 0.050, 6);
    // Bloodied linen bandage wraps on forearms
    r.limb(`forearm_${side}`, 'linen', fa, ha, 0.050, 0.040, 6);
    r.prism(`forearm_${side}`, 'oxblood', [fa[0] + sgn * 0.12, fa[1], fa[2]], 0.052, 0.048, 0.055, 6, [0, 0, Math.PI / 2]);
    r.prism(`forearm_${side}`, 'brass', [ha[0] - sgn * 0.03, ha[1], ha[2]], 0.045, 0.045, 0.032, 6, [0, 0, Math.PI / 2]);
  }

  // Bandaged shins & dark combat boots
  for (const side of ['l', 'r']) {
    const kn = r.pos(`shin_${side}`);
    const ft = r.pos(`foot_${side}`);
    r.prism(`shin_${side}`, 'oxblood', [kn[0], (kn[1] + ft[1]) * 0.55, kn[2]], 0.056, 0.052, 0.08, 6);
    r.box(`foot_${side}`, 'dark', [ft[0], ft[1] * 0.5, ft[2] + 0.04], [0.095, 0.075, 0.22]);
  }

  // TWIN HINGED BRASS SPECULUM BLADES on both hands (weapon_l and weapon_r)
  for (const side of ['l', 'r']) {
    const sgn = side === 'l' ? 1 : -1;
    const j = `weapon_${side}`;
    const wp = r.pos(j);
    // Finger-ring handle & trigger loop behind wrist
    r.limb(j, 'brass',
      [wp[0] - sgn * 0.05, wp[1] - 0.03, wp[2]],
      [wp[0] + sgn * 0.06, wp[1], wp[2]],
      0.016, 0.018, 5);
    // Finger guard bow
    r.limb(j, 'brass',
      [wp[0] - sgn * 0.04, wp[1] - 0.07, wp[2] + 0.01],
      [wp[0] + sgn * 0.05, wp[1] - 0.05, wp[2] + 0.01],
      0.011, 0.011, 4);
    // Hinged brass speculum collar / pivot drum
    r.prism(j, 'brass', [wp[0] + sgn * 0.07, wp[1], wp[2]], 0.034, 0.034, 0.042, 6, [Math.PI / 2, 0, 0]);
    // Ratchet screw pin
    r.limb(j, 'iron',
      [wp[0] + sgn * 0.05, wp[1] + 0.055, wp[2]],
      [wp[0] + sgn * 0.05, wp[1] - 0.055, wp[2]],
      0.008, 0.008, 4);
    // UPPER split-leaf blade (angled upward-outward for crisp V negative space!)
    r.blade(j, 'brass',
      [wp[0] + sgn * 0.08, wp[1] + 0.022, wp[2] + 0.01],
      [wp[0] + sgn * 0.50, wp[1] + 0.115, wp[2] + 0.07],
      0.046, 0.014, 0.04);
    // LOWER split-leaf blade (angled downward-outward for crisp V negative space!)
    r.blade(j, 'brass',
      [wp[0] + sgn * 0.08, wp[1] - 0.022, wp[2] + 0.01],
      [wp[0] + sgn * 0.48, wp[1] - 0.105, wp[2] + 0.07],
      0.044, 0.014, -0.04);
    // Bloodied tips on both leaves
    r.blade(j, 'oxblood',
      [wp[0] + sgn * 0.34, wp[1] + 0.08, wp[2] + 0.05],
      [wp[0] + sgn * 0.50, wp[1] + 0.115, wp[2] + 0.07],
      0.028, 0.015, 0.02);
    r.blade(j, 'oxblood',
      [wp[0] + sgn * 0.33, wp[1] - 0.075, wp[2] + 0.05],
      [wp[0] + sgn * 0.48, wp[1] - 0.105, wp[2] + 0.07],
      0.028, 0.015, -0.02);
  }

  return r.build();
}

// ---------------------------------------------------------------------------
// 4. IV-Candelabra Warden (Heavy Brute)
// ---------------------------------------------------------------------------
function buildIvCandelabraWarden() {
  const r = createHumanoidRig({
    name: 'iv_candelabra_warden',
    height: 2.15,
    legLength: 0.96,
    hipWidth: 0.165,
    shoulderWidth: 0.30,
    shoulderY: 1.66,
    upperArmLength: 0.35,
    forearmLength: 0.33,
    handLength: 0.13,
    torsoHunch: 0.06,
    neckY: 1.76,
    headY: 1.90,
    weakpointParent: 'chest',
    weakpointOffset: [0.22, 0.22, 0.13],
  });

  // Heavy hulking base
  r.addHumanoidBase({
    coat: 'hide',
    skin: 'hide',
    trim: 'hide',
    boot: 'dark',
    bulk: 1.38,
    includeHead: false,
  });

  const pPelvis = r.pos('pelvis');
  const pChest = r.pos('chest');
  const pNeck = r.pos('neck');
  const pHead = r.pos('head');

  // Thick stitched executioner-ward leather hood (matching lineup.png)
  r.loft('head', 'hide', [
    [pHead[1] - 0.14, 0.145, 0.145, pHead[0], pHead[2]],
    [pHead[1] - 0.02, 0.128, 0.138, pHead[0], pHead[2] + 0.01],
    [pHead[1] + 0.10, 0.118, 0.125, pHead[0], pHead[2] + 0.005],
    [pHead[1] + 0.20, 0.080, 0.085, pHead[0], pHead[2] - 0.005],
    [pHead[1] + 0.23, 0.036, 0.038, pHead[0], pHead[2] - 0.008],
  ], 7);
  // Center vertical hood suture seam + dark eyeholes + mouth slit
  addSutures(r, 'head',
    [pHead[0], pHead[1] + 0.21, pHead[2] + 0.095],
    [pHead[0], pHead[1] + 0.03, pHead[2] + 0.135],
    6, 0.036, [0, 0, 1]);
  r.box('head', 'dark', [pHead[0] - 0.040, pHead[1] + 0.035, pHead[2] + 0.128], [0.026, 0.020, 0.018]);
  r.box('head', 'dark', [pHead[0] + 0.040, pHead[1] + 0.035, pHead[2] + 0.128], [0.026, 0.020, 0.018]);
  r.box('jaw', 'dark', [pHead[0], pHead[1] - 0.050, pHead[2] + 0.128], [0.056, 0.032, 0.022]);
  // Heavy stitched hood collar mantle over shoulders
  r.loft('chest', 'hide', [
    [pChest[1] + 0.14, 0.34, 0.24, 0, pChest[2]],
    [pNeck[1] + 0.01, 0.20, 0.17, 0, pNeck[2]],
  ], 7);

  // Heavy rubberized oxblood surgical apron (broad chest bib + continuous waist + thick skirt)
  r.box('chest', 'oxblood', [0, pChest[1] + 0.02, pChest[2] + 0.19], [0.42, 0.42, 0.06], [0.05, 0, 0]);
  r.box('spine', 'oxblood', [0, (pPelvis[1] + pChest[1]) * 0.5, pChest[2] + 0.18], [0.40, 0.28, 0.06]);
  r.loft('pelvis', 'oxblood', [
    [pPelvis[1] - 0.56, 0.33, 0.23, 0, 0.025],
    [pPelvis[1] - 0.24, 0.30, 0.22, 0, 0.02],
    [pPelvis[1] + 0.06, 0.27, 0.21, 0, 0.015],
  ], 7, false, true);
  // Brass apron rivets / buckles & heavy waist belt
  r.loft('pelvis', 'dark', [
    [pPelvis[1] + 0.04, 0.285, 0.225, 0, 0.015],
    [pPelvis[1] + 0.11, 0.285, 0.225, 0, 0.015],
  ], 7);
  r.box('pelvis', 'brass', [-0.14, pChest[1] + 0.18, pChest[2] + 0.215], [0.036, 0.048, 0.022]);
  r.box('pelvis', 'brass', [0.14, pChest[1] + 0.18, pChest[2] + 0.215], [0.036, 0.048, 0.022]);
  // Hanging iron surgical kidney pan on left hip
  r.prism('pelvis', 'iron', [0.22, pPelvis[1] - 0.20, 0.16], 0.068, 0.068, 0.028, 7, [Math.PI / 2, 0.2, 0]);
  r.limb('pelvis', 'dark', [0.20, pPelvis[1] + 0.05, 0.16], [0.22, pPelvis[1] - 0.14, 0.16], 0.010, 0.010, 4);

  // Chalky bone splints & soaked teal bandages strapped to massive shoulders
  for (const side of ['l', 'r']) {
    const sgn = side === 'l' ? 1 : -1;
    const ua = r.pos(`upper_arm_${side}`);
    // Bone splint ribs along shoulder cap
    r.box(`shoulder_${side}`, 'bone', [ua[0] - sgn * 0.02, ua[1] + 0.09, ua[2] + 0.02], [0.15, 0.035, 0.055], [0, 0, -sgn * 0.22]);
    r.box(`shoulder_${side}`, 'bone', [ua[0] - sgn * 0.02, ua[1] + 0.07, ua[2] - 0.05], [0.14, 0.032, 0.045], [0, 0, -sgn * 0.18]);
    // Teal bandage wrap around upper arm
    r.prism(`upper_arm_${side}`, 'teal', [ua[0] + sgn * 0.12, ua[1], ua[2]], 0.098, 0.094, 0.11, 6, [0, 0, Math.PI / 2]);
  }
  // Left shoulder spliced tissue IV-port weakpoint
  const wpPos = r.pos('weakpoint');
  r.box('weakpoint', 'tissue', wpPos, [0.11, 0.09, 0.06], [0, 0.2, 0]);
  r.prism('weakpoint', 'brass', [wpPos[0] + 0.01, wpPos[1], wpPos[2] + 0.035], 0.028, 0.024, 0.036, 6, [Math.PI / 2, 0, 0]);
  // Heavy oxblood leather gauntlet on left forearm
  const faL = r.pos('forearm_l');
  const haL = r.pos('hand_l');
  r.limb('forearm_l', 'oxblood', faL, haL, 0.088, 0.072, 6);

  // Baggy teal ward trousers peeking beneath apron + heavy iron-toed boots
  for (const side of ['l', 'r']) {
    const kn = r.pos(`shin_${side}`);
    const ft = r.pos(`foot_${side}`);
    r.limb(`thigh_${side}`, 'teal', r.pos(`thigh_${side}`), kn, 0.135, 0.110, 6);
    r.limb(`shin_${side}`, 'dark', kn, ft, 0.095, 0.078, 6);
    r.box(`foot_${side}`, 'dark', [ft[0], ft[1] * 0.55, ft[2] + 0.05], [0.14, 0.10, 0.29]);
  }

  // TOWERING BRASS IV-DRIP CANDELABRA POLEARM in right hand (weapon_r)
  const wpR = r.pos('weapon_r');
  const staffX = wpR[0] - 0.04;
  const staffZ = wpR[2] + 0.03;
  // Main tarnished brass pole from floor to ~2.45m
  r.limb('weapon_r', 'brass', [staffX, 0.04, staffZ], [staffX, 2.38, staffZ], 0.022, 0.020, 6);
  // Tripod clawed IV-stand base at bottom
  for (let i = 0; i < 3; i++) {
    const a = (i / 3) * Math.PI * 2 + 0.4;
    r.limb('weapon_r', 'brass',
      [staffX, 0.20, staffZ],
      [staffX + Math.sin(a) * 0.22, 0.02, staffZ + Math.cos(a) * 0.22],
      0.016, 0.012, 4);
  }
  // Ornate central collar & crossarm bar
  r.prism('weapon_r', 'brass', [staffX, 1.92, staffZ], 0.045, 0.036, 0.08, 6);
  r.limb('weapon_r', 'brass', [staffX - 0.28, 1.96, staffZ], [staffX + 0.28, 1.96, staffZ], 0.016, 0.016, 5);
  // Curved upper candle arms
  r.limb('weapon_r', 'brass', [staffX - 0.26, 1.96, staffZ], [staffX - 0.28, 2.12, staffZ], 0.014, 0.014, 4);
  r.limb('weapon_r', 'brass', [staffX + 0.26, 1.96, staffZ], [staffX + 0.28, 2.12, staffZ], 0.014, 0.014, 4);

  // Three lit tallow candles (center highest + two side candles)
  addCandle(r, 'weapon_r', [staffX, 2.38, staffZ], 0.16, 0.022);
  addCandle(r, 'weapon_r', [staffX - 0.28, 2.12, staffZ], 0.14, 0.019);
  addCandle(r, 'weapon_r', [staffX + 0.28, 2.12, staffZ], 0.12, 0.018);

  // Two hanging glass IV-drip specimen phials suspended from crossarm hooks
  r.limb('weapon_r', 'iron', [staffX - 0.18, 1.96, staffZ], [staffX - 0.18, 1.82, staffZ], 0.007, 0.007, 4);
  r.phial('weapon_r', 'glass', [staffX - 0.18, 1.72, staffZ], 0.048, 0.17, [0, 0, 0.08], 'oxblood');

  r.limb('weapon_r', 'iron', [staffX + 0.19, 1.96, staffZ], [staffX + 0.19, 1.84, staffZ], 0.007, 0.007, 4);
  r.phial('weapon_r', 'glass', [staffX + 0.19, 1.74, staffZ], 0.044, 0.15, [0, 0, -0.06], 'ember');

  // Looping IV drip tube from phial down along pole
  r.ribbon('weapon_r', 'teal', [
    [staffX - 0.18, 1.62, staffZ],
    [staffX - 0.14, 1.38, staffZ + 0.05],
    [staffX - 0.02, 1.24, staffZ + 0.03],
    [staffX + 0.08, 1.44, staffZ + 0.02],
  ], 0.014, 0.010);

  return r.build();
}

// ---------------------------------------------------------------------------
// 5. Conjoined Choir-Matron (Boss)
// ---------------------------------------------------------------------------
function buildConjoinedChoirMatron() {
  const r = createHumanoidRig({
    name: 'conjoined_choir_matron',
    height: 2.22,
    legLength: 1.05,
    hipWidth: 0.15,
    shoulderWidth: 0.27,
    shoulderY: 1.76,
    upperArmLength: 0.35,
    forearmLength: 0.33,
    handLength: 0.12,
    torsoHunch: 0.02,
    neckY: 1.86,
    headY: 2.02,
    weakpointParent: 'chest',
    weakpointOffset: [0, 0.03, 0.14],
    extraJoints: [
      { name: 'head_l', parent: 'neck', offset: [0.115, 0.16, 0.02], role: 'head' },
      { name: 'head_r', parent: 'neck', offset: [-0.115, 0.16, 0.02], role: 'head' },
      { name: 'rib_door_l', parent: 'chest', offset: [0.19, 0.04, 0.13], role: 'extra' },
    ],
  });

  // Base robes & arms (exclude single head — we build twin conjoined heads!)
  r.addHumanoidBase({
    coat: 'oxblood',
    skin: 'porcelain',
    trim: 'oxblood',
    boot: 'dark',
    bulk: 1.15,
    includeHead: false,
  });

  const pPelvis = r.pos('pelvis');
  const pChest = r.pos('chest');
  const pNeck = r.pos('neck');
  const pHead = r.pos('head');

  // Sweeping floor-length oxblood liturgical habit skirt (matches hero_boss.png)
  r.loft('pelvis', 'oxblood', [
    [0.03, 0.44, 0.32, 0, 0.01],
    [0.42, 0.34, 0.25, 0, 0.01],
    [0.82, 0.25, 0.19, 0, 0.01],
    [pPelvis[1] + 0.08, 0.20, 0.16, 0, 0.01],
  ], 8, false, true);
  // Bloodstained linen liturgical center apron / tabard (draped cleanly over front of skirt)
  r.loft('pelvis', 'linen', [
    [pPelvis[1] - 0.72, 0.16, 0.025, 0, 0.28],
    [pPelvis[1] - 0.36, 0.145, 0.025, 0, 0.225],
    [pPelvis[1] + 0.05, 0.125, 0.025, 0, 0.175],
  ], 4, false, true);
  r.box('pelvis', 'oxblood', [0.02, pPelvis[1] - 0.38, 0.245], [0.13, 0.24, 0.022], [0.15, 0, 0.12]);
  // Leather belt & brass surgical turnbuckle clasp
  r.loft('pelvis', 'hide', [
    [pPelvis[1] + 0.02, 0.22, 0.175, 0, 0.01],
    [pPelvis[1] + 0.09, 0.22, 0.175, 0, 0.01],
  ], 7);
  r.box('pelvis', 'brass', [0, pPelvis[1] + 0.055, pPelvis[2] + 0.185], [0.065, 0.052, 0.024]);

  // Layered oxblood liturgical shoulder mantle / capelet
  r.loft('chest', 'oxblood', [
    [pChest[1] + 0.08, 0.35, 0.21, 0, pChest[2]],
    [pChest[1] + 0.22, 0.31, 0.19, 0, pChest[2]],
    [pNeck[1] + 0.01, 0.18, 0.14, 0, pNeck[2]],
  ], 7);

  // OPEN HINGED BONE-AND-BRASS RIBCAGE & GLOWING CHOIR-HEART WEAKPOINT (hero_boss.png)
  const wp = r.pos('weakpoint');
  // Recessed dark thoracic cavity + tissue bed
  r.box('chest', 'dark', [0, pChest[1] + 0.03, pChest[2] + 0.11], [0.30, 0.34, 0.09]);
  r.box('chest', 'tissue', [0, pChest[1] + 0.01, pChest[2] + 0.135], [0.24, 0.28, 0.05]);
  // Tarnished brass surgical frame around the split sternum cavity
  r.limb('chest', 'brass', [-0.17, pChest[1] + 0.21, pChest[2] + 0.16], [0.17, pChest[1] + 0.21, pChest[2] + 0.16], 0.016, 0.016, 5);
  r.limb('chest', 'brass', [-0.17, pChest[1] - 0.14, pChest[2] + 0.16], [0.17, pChest[1] - 0.14, pChest[2] + 0.16], 0.016, 0.016, 5);
  r.limb('chest', 'brass', [-0.17, pChest[1] - 0.14, pChest[2] + 0.16], [-0.17, pChest[1] + 0.21, pChest[2] + 0.16], 0.016, 0.016, 5);
  r.limb('chest', 'brass', [0.17, pChest[1] - 0.14, pChest[2] + 0.16], [0.17, pChest[1] + 0.21, pChest[2] + 0.16], 0.016, 0.016, 5);

  // Central bone sternum spine & right-side curved bone ribs
  r.limb('chest', 'bone', [0, pChest[1] - 0.12, pChest[2] + 0.165], [0, pChest[1] + 0.20, pChest[2] + 0.165], 0.018, 0.022, 5);
  for (let i = 0; i < 4; i++) {
    const ry = pChest[1] + 0.16 - i * 0.068;
    // Right chest ribs (fixed to sternum)
    r.limb('chest', 'bone', [0, ry, pChest[2] + 0.17], [-0.15, ry - 0.015, pChest[2] + 0.155], 0.015, 0.012, 4);
    // Upper left partial ribs above the glowing heart
    if (i < 2) {
      r.limb('chest', 'bone', [0, ry, pChest[2] + 0.17], [0.14, ry - 0.015, pChest[2] + 0.155], 0.015, 0.012, 4);
    }
  }

  // GLOWING CHOIR-HEART WEAKPOINT (ember core + membrane sac)
  r.prism('weakpoint', 'ember', [wp[0], wp[1] - 0.03, wp[2] + 0.03], 0.082, 0.068, 0.14, 6);
  r.prism('weakpoint', 'membrane', [wp[0], wp[1] - 0.03, wp[2] + 0.02], 0.095, 0.075, 0.11, 6);
  r.box('weakpoint', 'ember', [wp[0], wp[1] - 0.02, wp[2] + 0.075], [0.068, 0.088, 0.045]);

  // SWUNG-OPEN HINGED BRASS & BONE RIBCAGE DOOR on left chest (rib_door_l)
  // Angled outward ~60 deg to create the unmistakable open-cabinet silhouette from hero_boss.png!
  const rd = r.pos('rib_door_l');
  const doorOutX = rd[0] + 0.17;
  const doorOutZ = rd[2] + 0.15;
  // Brass hinge knuckles & outer door frame
  r.limb('rib_door_l', 'brass', [rd[0], rd[1] - 0.16, rd[2]], [rd[0], rd[1] + 0.17, rd[2]], 0.018, 0.018, 5);
  r.limb('rib_door_l', 'brass', [doorOutX, rd[1] - 0.15, doorOutZ], [doorOutX, rd[1] + 0.16, doorOutZ], 0.016, 0.016, 5);
  r.limb('rib_door_l', 'brass', [rd[0], rd[1] + 0.17, rd[2]], [doorOutX, rd[1] + 0.16, doorOutZ], 0.015, 0.015, 4);
  r.limb('rib_door_l', 'brass', [rd[0], rd[1] - 0.16, rd[2]], [doorOutX, rd[1] - 0.15, doorOutZ], 0.015, 0.015, 4);
  // Bone rib bars spanning the swung-open door
  for (let i = 0; i < 4; i++) {
    const ry = rd[1] + 0.11 - i * 0.072;
    r.limb('rib_door_l', 'bone', [rd[0], ry, rd[2]], [doorOutX, ry - 0.01, doorOutZ], 0.014, 0.012, 4);
  }

  // TWIN CONJOINED VEILED HEADS (head_l & head_r) + Tarnished Brass Halo-Retractor
  // Fused neck collar & suture seam
  r.loft('neck', 'linen', [
    [pNeck[1] - 0.04, 0.21, 0.14, 0, pNeck[2]],
    [pNeck[1] + 0.07, 0.18, 0.11, 0, pNeck[2]],
  ], 6);
  addSutures(r, 'neck',
    [0, pNeck[1] + 0.14, pNeck[2] + 0.10],
    [0, pNeck[1] - 0.02, pNeck[2] + 0.13],
    5, 0.036, [0, 0, 1]);

  // Brass halo-retractor arch bridging both heads (attached to center 'head' joint)
  r.limb('head', 'brass', [-0.21, pHead[1] + 0.10, pHead[2] - 0.02], [-0.11, pHead[1] + 0.26, pHead[2] - 0.02], 0.014, 0.014, 5);
  r.limb('head', 'brass', [-0.11, pHead[1] + 0.26, pHead[2] - 0.02], [0.11, pHead[1] + 0.26, pHead[2] - 0.02], 0.014, 0.014, 5);
  r.limb('head', 'brass', [0.11, pHead[1] + 0.26, pHead[2] - 0.02], [0.21, pHead[1] + 0.10, pHead[2] - 0.02], 0.014, 0.014, 5);

  for (const hName of ['head_l', 'head_r']) {
    const sgn = hName === 'head_l' ? 1 : -1;
    const hp = r.pos(hName);
    // Pale damp porcelain face
    r.loft(hName, 'porcelain', [
      [hp[1] - 0.08, 0.068, 0.078, hp[0], hp[2] + 0.01],
      [hp[1] + 0.02, 0.086, 0.098, hp[0], hp[2] + 0.015],
      [hp[1] + 0.12, 0.082, 0.092, hp[0], hp[2] + 0.005],
      [hp[1] + 0.17, 0.048, 0.052, hp[0], hp[2] - 0.005],
    ], 6);
    // Dark weeping eye sockets & brow suture band
    r.box(hName, 'dark', [hp[0] - 0.028, hp[1] + 0.032, hp[2] + 0.094], [0.024, 0.018, 0.014]);
    r.box(hName, 'dark', [hp[0] + 0.028, hp[1] + 0.032, hp[2] + 0.094], [0.024, 0.018, 0.014]);
    r.box(hName, 'dark', [hp[0], hp[1] - 0.035, hp[2] + 0.086], [0.030, 0.016, 0.014]);
    // Sweeping nun-veil / wimple hood draping down outer cheek & shoulders
    r.loft(hName, 'linen', [
      [hp[1] - 0.16, 0.115, 0.105, hp[0] + sgn * 0.025, hp[2] - 0.03],
      [hp[1] + 0.04, 0.105, 0.105, hp[0] + sgn * 0.012, hp[2] - 0.02],
      [hp[1] + 0.15, 0.098, 0.102, hp[0] + sgn * 0.005, hp[2] - 0.01],
      [hp[1] + 0.21, 0.056, 0.060, hp[0], hp[2] - 0.01],
    ], 6, false, true);
    // Blood-stained veil hem
    r.veil(hName, 'linen', [hp[0] + sgn * 0.085, hp[1] + 0.02, hp[2] - 0.01], 0.085, 0.125, 0.32, 0.035);
    r.box(hName, 'oxblood', [hp[0] + sgn * 0.095, hp[1] - 0.18, hp[2] + 0.01], [0.06, 0.08, 0.04]);
  }

  // Dark liturgical gloves on both forearms
  for (const side of ['l', 'r']) {
    r.limb(`forearm_${side}`, 'dark', r.pos(`forearm_${side}`), r.pos(`hand_${side}`), 0.058, 0.046, 6);
  }

  // TOWERING BAROQUE IV-CANDELABRA SCEPTER STAFF in right hand (weapon_r)
  const wpR = r.pos('weapon_r');
  const sx = wpR[0] - 0.04;
  const sz = wpR[2] + 0.02;
  r.limb('weapon_r', 'brass', [sx, 0.04, sz], [sx, 2.48, sz], 0.020, 0.020, 6);
  // Bottom finial spike
  r.prism('weapon_r', 'brass', [sx, 0.08, sz], 0.005, 0.034, 0.14, 5);
  // Ornate candelabra crown arms
  r.prism('weapon_r', 'brass', [sx, 2.02, sz], 0.048, 0.038, 0.09, 6);
  r.limb('weapon_r', 'brass', [sx - 0.30, 2.08, sz], [sx + 0.30, 2.08, sz], 0.015, 0.015, 5);
  r.limb('weapon_r', 'brass', [sx - 0.29, 2.08, sz], [sx - 0.31, 2.24, sz], 0.013, 0.013, 4);
  r.limb('weapon_r', 'brass', [sx + 0.29, 2.08, sz], [sx + 0.31, 2.24, sz], 0.013, 0.013, 4);
  r.limb('weapon_r', 'brass', [sx - 0.14, 2.08, sz], [sx - 0.15, 2.34, sz], 0.013, 0.013, 4);
  r.limb('weapon_r', 'brass', [sx + 0.14, 2.08, sz], [sx + 0.15, 2.34, sz], 0.013, 0.013, 4);
  // 5 lit liturgical candles
  addCandle(r, 'weapon_r', [sx, 2.48, sz], 0.16, 0.020);
  addCandle(r, 'weapon_r', [sx - 0.15, 2.34, sz], 0.13, 0.017);
  addCandle(r, 'weapon_r', [sx + 0.15, 2.34, sz], 0.13, 0.017);
  addCandle(r, 'weapon_r', [sx - 0.31, 2.24, sz], 0.11, 0.016);
  addCandle(r, 'weapon_r', [sx + 0.31, 2.24, sz], 0.11, 0.016);
  // Hanging blood phials under the candelabra arms
  r.phial('weapon_r', 'glass', [sx - 0.22, 1.92, sz], 0.038, 0.14, [0, 0, 0.05], 'oxblood');
  r.phial('weapon_r', 'glass', [sx + 0.22, 1.92, sz], 0.038, 0.14, [0, 0, -0.05], 'oxblood');
  // Drooping IV tube from phials
  r.ribbon('weapon_r', 'teal', [
    [sx - 0.22, 1.83, sz],
    [sx - 0.12, 1.54, sz + 0.05],
    [sx + 0.10, 1.48, sz + 0.04],
  ], 0.012, 0.008);

  // SURGICAL BELL-CENSER hanging from left hand (weapon_l)
  const wpL = r.pos('weapon_l');
  r.limb('weapon_l', 'iron', [wpL[0], wpL[1], wpL[2]], [wpL[0] + 0.03, wpL[1] - 0.34, wpL[2]], 0.009, 0.009, 4);
  r.bell('weapon_l', 'brass', [wpL[0] + 0.03, wpL[1] - 0.54, wpL[2]], 0.105, 0.038, 0.20, 7);

  return r.build();
}

// ---------------------------------------------------------------------------
// Export all 5 models
// ---------------------------------------------------------------------------
async function main() {
  const specs = [
    { slug: 'suture_veiled_orderly', build: buildSutureVeiledOrderly, style: 'skirmisher', hunch: 0.18 },
    { slug: 'tracheotomy_cantor', build: buildTracheotomyCantor, style: 'ranged', hunch: -0.05 },
    { slug: 'speculum_duelist', build: buildSpeculumDuelist, style: 'duelist', hunch: 0.08 },
    { slug: 'iv_candelabra_warden', build: buildIvCandelabraWarden, style: 'brute', hunch: 0.20 },
    { slug: 'conjoined_choir_matron', build: buildConjoinedChoirMatron, style: 'boss', hunch: 0.06 },
  ];

  console.log(`Building ${specs.length} Sanatorium Choir models into ${OUT_DIR}...`);
  for (const spec of specs) {
    const built = spec.build();
    const res = await exportEnemyPair(built, OUT_DIR, spec.slug, {
      style: spec.style,
      hunch: spec.hunch,
    });
    console.log(
      `  [ok] ${spec.slug}: ${built.triangles} tris, ${built.bones.length} joints, ` +
      `size=[${built.bounds.size.map((v) => v.toFixed(2)).join(', ')}]m`
    );
  }
  console.log('Done.');
}

main().catch((err) => {
  console.error(err);
  process.exit(1);
});
