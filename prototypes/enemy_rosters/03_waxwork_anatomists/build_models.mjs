#!/usr/bin/env node
// Build script for Alternate Enemy Roster 03: The Waxwork Anatomists
// Generates 5 PSX/Saturn faceted low-poly T-posed rigged GLBs + 60-frame animated MD3s.

import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { createHumanoidRig, exportEnemyPair } from '../shared/psx_kit.mjs';

const __dirname = dirname(fileURLToPath(import.meta.url));
const OUT_DIR = join(__dirname, 'models');

// ---------------------------------------------------------------------------
// Shared Anatomy Helpers
// ---------------------------------------------------------------------------
function addDeathMaskHead(r, { mat = 'porcelain', tint = [1, 1, 1], eyeMat = 'dark', scale = 1.0, browRidge = true, jawClasp = false } = {}) {
  const s = (r.targetHeight / 1.85) * scale;
  const h = r.pos('head');
  const [hx, hy, hz] = h;

  // Chiseled oval mannequin cranium & mask
  r.loft('head', mat, [
    [hy - 0.095 * s, 0.052 * s, 0.068 * s, hx, hz + 0.010 * s],
    [hy - 0.045 * s, 0.076 * s, 0.092 * s, hx, hz + 0.012 * s],
    [hy + 0.020 * s, 0.090 * s, 0.106 * s, hx, hz + 0.006 * s],
    [hy + 0.095 * s, 0.086 * s, 0.100 * s, hx, hz],
    [hy + 0.145 * s, 0.054 * s, 0.064 * s, hx, hz - 0.004 * s],
  ], 6, true, true, tint);

  // Hollow dark eye sockets
  for (const sx of [-1, 1]) {
    r.box('head', eyeMat, [hx + sx * 0.033 * s, hy + 0.022 * s, hz + 0.096 * s], [0.026 * s, 0.020 * s, 0.018 * s], [0, sx * 0.22, 0]);
  }
  // Subtle nose bridge
  r.prism('head', mat, [hx, hy + 0.004 * s, hz + 0.104 * s], 0.012 * s, 0.007 * s, 0.038 * s, 4, [0.18, 0, 0], tint);

  if (browRidge) {
    r.box('head', mat, [hx, hy + 0.046 * s, hz + 0.095 * s], [0.096 * s, 0.016 * s, 0.024 * s], [0, 0, 0], tint);
  }
  if (jawClasp) {
    r.box('jaw', 'brass', [hx, hy - 0.072 * s, hz + 0.076 * s], [0.042 * s, 0.018 * s, 0.024 * s]);
    r.box('head', 'dark', [hx, hy - 0.046 * s, hz + 0.090 * s], [0.032 * s, 0.008 * s, 0.012 * s]);
  }
}

function addBrassHinge(r, joint, center, radius = 0.042) {
  r.prism(joint, 'brass', center, radius, radius, radius * 0.95, 6, [0, 0, Math.PI * 0.5]);
  r.prism(joint, 'iron', center, radius * 0.52, radius * 0.52, radius * 1.45, 5, [0, 0, Math.PI * 0.5]);
}

function addCandle(r, joint, basePos, height, radius, flameHeight = 0.045) {
  const [x, y, z] = basePos;
  r.prism(joint, 'wax', [x, y + height * 0.5, z], radius * 1.12, radius * 0.88, height, 5);
  // Melted wax drip collar
  r.prism(joint, 'wax', [x, y + height * 0.12, z], radius * 1.45, radius * 1.15, height * 0.22, 5);
  // Glowing candle flame
  r.prism(joint, 'ember', [x, y + height + flameHeight * 0.45, z], radius * 0.65, 0.003, flameHeight, 4, [0, 0, 0], [1.15, 1.1, 1.0]);
}

// ---------------------------------------------------------------------------
// 1. Articulated Ecorche (Skirmisher, 1.72 m)
// ---------------------------------------------------------------------------
function buildArticulatedEcorche() {
  const r = createHumanoidRig({
    name: 'articulated_ecorche',
    height: 1.72,
    shoulderWidth: 0.195,
    hipWidth: 0.098,
    torsoHunch: 0.035,
    weakpointParent: 'neck',
    weakpointOffset: [0, 0.01, 0.06],
  });
  const s = 1.72 / 1.85;

  const pPelvis = r.pos('pelvis');
  const pSpine = r.pos('spine');
  const pChest = r.pos('chest');
  const pNeck = r.pos('neck');
  const pHead = r.pos('head');

  // Flayed anatomical torso (striated wet red tissue + bone landmarks)
  r.loft('pelvis', 'tissue', [
    [pPelvis[1] - 0.08 * s, 0.125 * s, 0.092 * s, 0, 0],
    [pPelvis[1] + 0.07 * s, 0.118 * s, 0.088 * s, 0, 0],
  ], 6);
  // Chalky bone iliac crests
  for (const sx of [-1, 1]) {
    r.limb('pelvis', 'bone', [sx * 0.05 * s, pPelvis[1] - 0.05 * s, 0.07 * s], [sx * 0.125 * s, pPelvis[1] + 0.04 * s, 0.04 * s], 0.018 * s, 0.014 * s, 5);
  }

  r.loft('spine', 'tissue', [
    [pSpine[1] - 0.09 * s, 0.112 * s, 0.086 * s, 0, pSpine[2]],
    [pChest[1] - 0.05 * s, 0.138 * s, 0.105 * s, 0, pChest[2]],
  ], 6);
  // Sculpted abdominal muscle plates & linea alba bone/tendon strip
  r.box('spine', 'bone', [0, pSpine[1] + 0.02 * s, pSpine[2] + 0.092 * s], [0.022 * s, 0.19 * s, 0.016 * s]);
  for (const sx of [-1, 1]) {
    for (let row = 0; row < 3; row++) {
      r.box('spine', 'tissue', [sx * 0.042 * s, pSpine[1] - 0.04 * s + row * 0.065 * s, pSpine[2] + 0.086 * s], [0.048 * s, 0.048 * s, 0.026 * s], [0, sx * 0.18, 0]);
    }
  }

  r.loft('chest', 'tissue', [
    [pChest[1] - 0.05 * s, 0.142 * s, 0.108 * s, 0, pChest[2]],
    [pChest[1] + 0.13 * s, 0.185 * s, 0.125 * s, 0, pChest[2]],
    [pNeck[1], 0.092 * s, 0.078 * s, 0, pNeck[2]],
  ], 6);
  // Pectoral muscle plates + prominent bone clavicles & sternum
  for (const sx of [-1, 1]) {
    r.box('chest', 'tissue', [sx * 0.074 * s, pChest[1] + 0.08 * s, pChest[2] + 0.105 * s], [0.108 * s, 0.085 * s, 0.036 * s], [0.08, sx * 0.22, 0]);
    r.limb('chest', 'bone', [0, pNeck[1] - 0.02 * s, pNeck[2] + 0.065 * s], [sx * 0.18 * s, pNeck[1] - 0.03 * s, pChest[2] + 0.045 * s], 0.016 * s, 0.013 * s, 5);
  }
  r.box('chest', 'bone', [0, pChest[1] + 0.06 * s, pChest[2] + 0.118 * s], [0.026 * s, 0.15 * s, 0.018 * s]);

  // Neck tendons + unpinned brass cervical hinge (weakpoint)
  r.limb('neck', 'tissue', [pNeck[0], pNeck[1] - 0.02 * s, pNeck[2]], [pHead[0], pHead[1] - 0.04 * s, pHead[2]], 0.050 * s, 0.044 * s, 6);
  r.prism('neck', 'brass', [pNeck[0], pNeck[1] + 0.03 * s, pNeck[2] + 0.02 * s], 0.058 * s, 0.054 * s, 0.036 * s, 6);
  r.box('neck', 'brass', [pNeck[0], pNeck[1] + 0.03 * s, pNeck[2] + 0.062 * s], [0.034 * s, 0.044 * s, 0.026 * s]);

  // Cracked porcelain-wax death-mask head
  addDeathMaskHead(r, { mat: 'porcelain', tint: [1.0, 0.96, 0.88], scale: 0.96 });

  // Arms in T-pose: asymmetric exposed bone+brass upper_arm_l (matches concept art!)
  for (const side of ['l', 'r']) {
    const sh = r.pos(`shoulder_${side}`);
    const ua = r.pos(`upper_arm_${side}`);
    const fa = r.pos(`forearm_${side}`);
    const ha = r.pos(`hand_${side}`);
    const wp = r.pos(`weapon_${side}`);

    if (side === 'l') {
      // Exposed chalky bone humerus + brass shoulder ball-joint & tension strut
      addBrassHinge(r, 'shoulder_l', ua, 0.046 * s);
      r.limb('upper_arm_l', 'bone', ua, fa, 0.026 * s, 0.022 * s, 5);
      r.limb('upper_arm_l', 'brass', [ua[0], ua[1] + 0.026 * s, ua[2] + 0.018 * s], [fa[0], fa[1] + 0.022 * s, fa[2] + 0.018 * s], 0.009 * s, 0.009 * s, 4);
    } else {
      r.limb('shoulder_r', 'tissue', sh, ua, 0.062 * s, 0.056 * s, 6);
      r.limb('upper_arm_r', 'tissue', ua, fa, 0.050 * s, 0.040 * s, 6);
    }
    // Brass elbow hinge pin
    addBrassHinge(r, `forearm_${side}`, fa, 0.038 * s);
    r.limb(`forearm_${side}`, 'tissue', fa, ha, 0.042 * s, 0.030 * s, 6);
    r.limb(`forearm_${side}`, 'bone', [fa[0], fa[1] - 0.022 * s, fa[2] + 0.018 * s], [ha[0], ha[1] - 0.015 * s, ha[2] + 0.012 * s], 0.011 * s, 0.009 * s, 4);
    // Skeletal hand + wrist brass pin
    r.prism(`hand_${side}`, 'brass', ha, 0.028 * s, 0.026 * s, 0.024 * s, 5, [0, 0, Math.PI * 0.5]);
    r.limb(`hand_${side}`, 'bone', ha, wp, 0.028 * s, 0.020 * s, 5);
  }

  // Bone-and-iron surgical scalpels wired to hands (primary on weapon_r, secondary claw on weapon_l)
  const wR = r.pos('weapon_r');
  r.limb('weapon_r', 'brass', [wR[0] + 0.02 * s, wR[1], wR[2]], [wR[0] - 0.08 * s, wR[1], wR[2]], 0.014 * s, 0.012 * s, 5);
  r.blade('weapon_r', 'bone', [wR[0] - 0.06 * s, wR[1], wR[2]], [wR[0] - 0.34 * s, wR[1] - 0.03 * s, wR[2] + 0.04 * s], 0.038 * s, 0.010 * s, 0.08);
  r.blade('weapon_r', 'iron', [wR[0] - 0.04 * s, wR[1] - 0.025 * s, wR[2] + 0.015 * s], [wR[0] - 0.24 * s, wR[1] - 0.07 * s, wR[2] + 0.03 * s], 0.022 * s, 0.008 * s, 0.04);

  const wL = r.pos('weapon_l');
  r.blade('weapon_l', 'bone', [wL[0] + 0.02 * s, wL[1], wL[2]], [wL[0] + 0.24 * s, wL[1] - 0.03 * s, wL[2] + 0.03 * s], 0.028 * s, 0.009 * s, -0.06);
  r.blade('weapon_l', 'iron', [wL[0] + 0.01 * s, wL[1] - 0.022 * s, wL[2] + 0.015 * s], [wL[0] + 0.19 * s, wL[1] - 0.065 * s, wL[2] + 0.025 * s], 0.018 * s, 0.007 * s, -0.04);

  // Legs: flayed tissue thighs & shins, brass knee discs, bone tendon strips & skeletal feet
  for (const side of ['l', 'r']) {
    const th = r.pos(`thigh_${side}`);
    const kn = r.pos(`shin_${side}`);
    const ft = r.pos(`foot_${side}`);
    r.limb(`thigh_${side}`, 'tissue', th, kn, 0.072 * s, 0.050 * s, 6);
    r.limb(`thigh_${side}`, 'bone', [th[0], th[1], th[2] + 0.052 * s], [kn[0], kn[1], kn[2] + 0.042 * s], 0.014 * s, 0.012 * s, 4);
    // Brass knee cap & hinge
    r.prism(`shin_${side}`, 'brass', [kn[0], kn[1], kn[2] + 0.036 * s], 0.032 * s, 0.028 * s, 0.026 * s, 6, [Math.PI * 0.5, 0, 0]);
    r.limb(`shin_${side}`, 'tissue', kn, ft, 0.048 * s, 0.032 * s, 6);
    r.limb(`shin_${side}`, 'bone', [kn[0], kn[1], kn[2] + 0.034 * s], [ft[0], ft[1], ft[2] + 0.024 * s], 0.013 * s, 0.010 * s, 4);
    r.box(`foot_${side}`, 'bone', [ft[0], ft[1] * 0.45, ft[2] + 0.045 * s], [0.078 * s, 0.052 * s, 0.19 * s]);
  }

  return r.build();
}

// ---------------------------------------------------------------------------
// 2. Specimen-Jar Injector (Ranged, 1.82 m + dorsal jar rack)
// ---------------------------------------------------------------------------
function buildSpecimenJarInjector() {
  const r = createHumanoidRig({
    name: 'specimen_jar_injector',
    height: 1.82,
    shoulderWidth: 0.195,
    hipWidth: 0.10,
    torsoHunch: 0.045,
    weakpointParent: 'chest',
    weakpointOffset: [0, 0.25, -0.05],
  });
  const s = 1.82 / 1.85;
  const cadaverTint = [0.76, 0.84, 0.84];

  const pPelvis = r.pos('pelvis');
  const pSpine = r.pos('spine');
  const pChest = r.pos('chest');
  const pNeck = r.pos('neck');
  const pHead = r.pos('head');

  // Gaunt cadaveric torso with exposed ribs & oxblood harness straps
  r.loft('pelvis', 'dark', [
    [pPelvis[1] - 0.08 * s, 0.125 * s, 0.095 * s, 0, 0],
    [pPelvis[1] + 0.07 * s, 0.120 * s, 0.092 * s, 0, 0],
  ], 6);
  r.loft('spine', 'linen', [
    [pSpine[1] - 0.09 * s, 0.105 * s, 0.082 * s, 0, pSpine[2]],
    [pChest[1] - 0.05 * s, 0.132 * s, 0.100 * s, 0, pChest[2]],
  ], 6, true, true, cadaverTint);
  r.loft('chest', 'linen', [
    [pChest[1] - 0.05 * s, 0.132 * s, 0.100 * s, 0, pChest[2]],
    [pChest[1] + 0.13 * s, 0.172 * s, 0.118 * s, 0, pChest[2]],
    [pNeck[1], 0.088 * s, 0.075 * s, 0, pNeck[2]],
  ], 6, true, true, cadaverTint);

  // Exposed bone ribs across chest
  for (let i = 0; i < 4; i++) {
    const ry = pChest[1] - 0.03 * s + i * 0.044 * s;
    for (const sx of [-1, 1]) {
      r.limb('chest', 'bone', [sx * 0.02 * s, ry, pChest[2] + 0.112 * s], [sx * 0.145 * s, ry - 0.012 * s, pChest[2] + 0.035 * s], 0.011 * s, 0.010 * s, 4);
    }
  }

  // Oxblood leather harness straps & brass buckles
  for (const sx of [-1, 1]) {
    r.ribbon('chest', 'oxblood', [
      [sx * 0.10 * s, pNeck[1] - 0.01 * s, pChest[2] + 0.08 * s],
      [sx * 0.07 * s, pChest[1] + 0.03 * s, pChest[2] + 0.124 * s],
      [sx * 0.09 * s, pSpine[1] - 0.02 * s, pSpine[2] + 0.098 * s],
    ], 0.034 * s, 0.016 * s);
  }
  r.box('chest', 'brass', [0, pChest[1] + 0.03 * s, pChest[2] + 0.126 * s], [0.056 * s, 0.042 * s, 0.024 * s]);

  // Two front/rib teal specimen phials strapped to lower ribs
  for (const sx of [-1, 1]) {
    r.phial('chest', 'glass', [sx * 0.105 * s, pSpine[1] + 0.055 * s, pChest[2] + 0.098 * s], 0.028 * s, 0.125 * s, [0.12, 0, -sx * 0.22], 'teal');
  }

  // ICONIC DORSAL SPECIMEN JARS (3 pressurized teal glass jars rising above shoulders in a brass yoke!)
  // Brass dorsal yoke frame
  r.box('chest', 'brass', [0, pChest[1] + 0.12 * s, pChest[2] - 0.115 * s], [0.24 * s, 0.065 * s, 0.055 * s]);
  r.limb('chest', 'brass', [-0.10 * s, pChest[1] + 0.14 * s, pChest[2] - 0.12 * s], [-0.21 * s, pNeck[1] + 0.16 * s, pChest[2] - 0.12 * s], 0.018 * s, 0.014 * s, 5);
  r.limb('chest', 'brass', [0.10 * s, pChest[1] + 0.14 * s, pChest[2] - 0.12 * s], [0.21 * s, pNeck[1] + 0.16 * s, pChest[2] - 0.12 * s], 0.018 * s, 0.014 * s, 5);

  // Left & right angled large dorsal specimen jars + central top phial
  r.phial('chest', 'glass', [-0.185 * s, pNeck[1] + 0.12 * s, pChest[2] - 0.10 * s], 0.064 * s, 0.27 * s, [-0.10, 0, 0.42], 'teal');
  r.phial('chest', 'glass', [0.185 * s, pNeck[1] + 0.12 * s, pChest[2] - 0.10 * s], 0.064 * s, 0.27 * s, [-0.10, 0, -0.42], 'teal');
  r.phial('chest', 'glass', [0, pNeck[1] + 0.18 * s, pChest[2] - 0.145 * s], 0.052 * s, 0.22 * s, [-0.18, 0, 0], 'teal');

  // Feed tubing from dorsal rack into right shoulder
  r.limb('chest', 'dark', [-0.14 * s, pNeck[1] + 0.06 * s, pChest[2] - 0.07 * s], r.pos('shoulder_r', [0, 0.03 * s, 0]), 0.014 * s, 0.012 * s, 5);

  // Neck & Gaunt Cadaver Head with brass ocular loupe on right eye (-X)
  r.limb('neck', 'linen', [pNeck[0], pNeck[1] - 0.02 * s, pNeck[2]], [pHead[0], pHead[1] - 0.04 * s, pHead[2]], 0.046 * s, 0.042 * s, 6, cadaverTint);
  addDeathMaskHead(r, { mat: 'linen', tint: cadaverTint, scale: 0.94, browRidge: true });
  // Brass ocular loupe screwed into right orbit (-X)
  r.prism('head', 'brass', [pHead[0] - 0.036 * s, pHead[1] + 0.022 * s, pHead[2] + 0.108 * s], 0.022 * s, 0.018 * s, 0.040 * s, 6, [Math.PI * 0.5, 0, 0]);
  r.prism('head', 'teal', [pHead[0] - 0.036 * s, pHead[1] + 0.022 * s, pHead[2] + 0.126 * s], 0.015 * s, 0.015 * s, 0.010 * s, 6, [Math.PI * 0.5, 0, 0]);

  // Arms in T-pose
  for (const side of ['l', 'r']) {
    const sh = r.pos(`shoulder_${side}`);
    const ua = r.pos(`upper_arm_${side}`);
    const fa = r.pos(`forearm_${side}`);
    const ha = r.pos(`hand_${side}`);
    const wp = r.pos(`weapon_${side}`);

    r.limb(`shoulder_${side}`, 'linen', sh, ua, 0.056 * s, 0.050 * s, 6, cadaverTint);
    r.limb(`upper_arm_${side}`, 'linen', ua, fa, 0.046 * s, 0.038 * s, 6, cadaverTint);
    if (side === 'l') {
      r.limb('forearm_l', 'linen', fa, ha, 0.038 * s, 0.028 * s, 6, cadaverTint);
      r.limb('hand_l', 'linen', ha, wp, 0.028 * s, 0.020 * s, 5, cadaverTint);
    } else {
      // RIGHT ARM: Heavy Brass Syringe-Gauntlet Emitter (matches concept art!)
      r.limb('forearm_r', 'brass', [fa[0] + 0.02 * s, fa[1], fa[2]], [ha[0] - 0.04 * s, ha[1], ha[2]], 0.068 * s, 0.072 * s, 6);
      // Rear brass plunger / T-handle sticking above gauntlet
      r.limb('forearm_r', 'brass', [fa[0] - 0.02 * s, fa[1] + 0.06 * s, fa[2]], [fa[0] + 0.08 * s, fa[1] + 0.14 * s, fa[2]], 0.014 * s, 0.012 * s, 5);
      r.box('forearm_r', 'brass', [fa[0] + 0.09 * s, fa[1] + 0.15 * s, fa[2]], [0.022 * s, 0.075 * s, 0.026 * s]);
      // Three pressurized teal glass barrels mounted around the emitter
      const midX = (ha[0] + wp[0]) * 0.5 - 0.06 * s;
      for (const [dy, dz] of [[0.045 * s, 0.022 * s], [-0.045 * s, 0.022 * s], [0, -0.048 * s]]) {
        r.phial('hand_r', 'glass', [midX, ha[1] + dy, ha[2] + dz], 0.024 * s, 0.19 * s, [0, 0, Math.PI * 0.5], 'teal');
      }
      // Front brass nozzle collar + 3 hypodermic emitter needles on weapon_r
      r.prism('weapon_r', 'brass', [wp[0] - 0.09 * s, wp[1], wp[2]], 0.066 * s, 0.056 * s, 0.048 * s, 6, [0, 0, Math.PI * 0.5]);
      for (const [dy, dz] of [[0.032 * s, 0.016 * s], [-0.032 * s, 0.016 * s], [0, -0.034 * s]]) {
        r.limb('weapon_r', 'iron', [wp[0] - 0.10 * s, wp[1] + dy, wp[2] + dz], [wp[0] - 0.27 * s, wp[1] + dy * 0.7, wp[2] + dz * 0.7], 0.010 * s, 0.002 * s, 4);
      }
    }
  }

  // Gaunt legs
  for (const side of ['l', 'r']) {
    const th = r.pos(`thigh_${side}`);
    const kn = r.pos(`shin_${side}`);
    const ft = r.pos(`foot_${side}`);
    r.limb(`thigh_${side}`, 'linen', th, kn, 0.064 * s, 0.046 * s, 6, cadaverTint);
    r.limb(`shin_${side}`, 'linen', kn, ft, 0.044 * s, 0.030 * s, 6, cadaverTint);
    r.box(`foot_${side}`, 'dark', [ft[0], ft[1] * 0.48, ft[2] + 0.04 * s], [0.080 * s, 0.055 * s, 0.195 * s]);
  }

  return r.build();
}

// ---------------------------------------------------------------------------
// 3. Caliper-Limb Dissector (Duelist, 1.92 m)
// ---------------------------------------------------------------------------
function buildCaliperLimbDissector() {
  const r = createHumanoidRig({
    name: 'caliper_limb_dissector',
    height: 1.92,
    shoulderWidth: 0.205,
    hipWidth: 0.102,
    torsoHunch: 0.015,
    weakpointParent: 'chest',
    weakpointOffset: [0, 0.04, 0.125],
  });
  const s = 1.92 / 1.85;
  const waxSkinTint = [0.86, 0.84, 0.80];

  const pPelvis = r.pos('pelvis');
  const pSpine = r.pos('spine');
  const pChest = r.pos('chest');
  const pNeck = r.pos('neck');
  const pHead = r.pos('head');

  // Poised pale mannequin torso
  r.loft('pelvis', 'oxblood', [
    [pPelvis[1] - 0.08 * s, 0.132 * s, 0.098 * s, 0, 0],
    [pPelvis[1] + 0.07 * s, 0.126 * s, 0.094 * s, 0, 0],
  ], 6);
  r.loft('spine', 'linen', [
    [pSpine[1] - 0.09 * s, 0.114 * s, 0.088 * s, 0, pSpine[2]],
    [pChest[1] - 0.05 * s, 0.144 * s, 0.106 * s, 0, pChest[2]],
  ], 6, true, true, waxSkinTint);
  r.loft('chest', 'linen', [
    [pChest[1] - 0.05 * s, 0.144 * s, 0.106 * s, 0, pChest[2]],
    [pChest[1] + 0.14 * s, 0.188 * s, 0.124 * s, 0, pChest[2]],
    [pNeck[1], 0.094 * s, 0.080 * s, 0, pNeck[2]],
  ], 6, true, true, waxSkinTint);

  // Exposed wet sternal muscle gap (weakpoint)
  r.box('chest', 'tissue', [0, pChest[1] + 0.05 * s, pChest[2] + 0.116 * s], [0.072 * s, 0.145 * s, 0.026 * s]);

  // Oxblood surgical harness + short parted surgical apron
  for (const sx of [-1, 1]) {
    r.ribbon('chest', 'oxblood', [
      [sx * 0.105 * s, pNeck[1] - 0.01 * s, pChest[2] + 0.085 * s],
      [sx * 0.095 * s, pChest[1] + 0.04 * s, pChest[2] + 0.122 * s],
      [sx * 0.045 * s, pSpine[1] - 0.04 * s, pSpine[2] + 0.098 * s],
    ], 0.036 * s, 0.015 * s);
  }
  // Chest horizontal strap + brass buckle
  r.box('chest', 'oxblood', [0, pChest[1] + 0.10 * s, pChest[2] + 0.120 * s], [0.22 * s, 0.030 * s, 0.022 * s]);
  r.box('chest', 'brass', [0.065 * s, pChest[1] + 0.10 * s, pChest[2] + 0.128 * s], [0.038 * s, 0.040 * s, 0.018 * s]);
  // Waist belt + central brass O-ring + parted oxblood apron panels
  r.prism('spine', 'oxblood', [0, pSpine[1] - 0.03 * s, pSpine[2]], 0.124 * s, 0.122 * s, 0.042 * s, 6);
  r.prism('spine', 'brass', [0, pSpine[1] - 0.03 * s, pSpine[2] + 0.104 * s], 0.032 * s, 0.032 * s, 0.018 * s, 6, [Math.PI * 0.5, 0, 0]);
  r.veil('pelvis', 'oxblood', [0, pPelvis[1] + 0.02 * s, -0.09 * s], 0.24 * s, 0.30 * s, 0.42 * s, 0.04 * s);
  for (const sx of [-1, 1]) {
    r.veil('pelvis', 'oxblood', [sx * 0.095 * s, pPelvis[1] + 0.02 * s, 0.08 * s], 0.11 * s, 0.14 * s, 0.36 * s, 0.03 * s);
  }

  // Neck & Cracked Porcelain Death-Mask
  r.limb('neck', 'linen', [pNeck[0], pNeck[1] - 0.02 * s, pNeck[2]], [pHead[0], pHead[1] - 0.04 * s, pHead[2]], 0.048 * s, 0.044 * s, 6, waxSkinTint);
  addDeathMaskHead(r, { mat: 'porcelain', tint: [0.96, 0.98, 1.0], scale: 1.0, jawClasp: true });

  // Arms in T-pose with TWIN HINGED BRASS SURGICAL CALIPER BLADES on BOTH forearms!
  for (const side of ['l', 'r']) {
    const dir = side === 'l' ? 1 : -1;
    const sh = r.pos(`shoulder_${side}`);
    const ua = r.pos(`upper_arm_${side}`);
    const fa = r.pos(`forearm_${side}`);
    const ha = r.pos(`hand_${side}`);
    const wp = r.pos(`weapon_${side}`);

    r.limb(`shoulder_${side}`, 'linen', sh, ua, 0.062 * s, 0.054 * s, 6, waxSkinTint);
    r.limb(`upper_arm_${side}`, 'linen', ua, fa, 0.050 * s, 0.040 * s, 6, waxSkinTint);
    if (side === 'r') {
      // Oxblood bicep strap (from concept art)
      r.prism('upper_arm_r', 'oxblood', [(ua[0] + fa[0]) * 0.5, ua[1], ua[2]], 0.052 * s, 0.052 * s, 0.036 * s, 6, [0, 0, Math.PI * 0.5]);
    }

    // Heavy tarnished brass caliper cuff encasing forearm
    r.limb(`forearm_${side}`, 'brass', fa, ha, 0.052 * s, 0.046 * s, 6);
    r.prism(`forearm_${side}`, 'brass', [fa[0] + dir * 0.03 * s, fa[1], fa[2]], 0.060 * s, 0.056 * s, 0.032 * s, 6, [0, 0, Math.PI * 0.5]);
    r.prism(`forearm_${side}`, 'brass', [ha[0] - dir * 0.02 * s, ha[1], ha[2]], 0.054 * s, 0.052 * s, 0.032 * s, 6, [0, 0, Math.PI * 0.5]);

    // Open ring-hinge yoke at wrist -> central scissor pivot -> twin curved caliper blades!
    const pivotX = wp[0] + dir * 0.12 * s;
    const tipX = wp[0] + dir * 0.42 * s;
    for (const sy of [-1, 1]) {
      // Bowed open hinge loop from cuff to central pivot
      const p0 = [ha[0], ha[1] + sy * 0.036 * s, ha[2]];
      const pMid = [wp[0] + dir * 0.03 * s, wp[1] + sy * 0.072 * s, wp[2]];
      const pPiv = [pivotX, wp[1] + sy * 0.012 * s, wp[2]];
      r.limb(`hand_${side}`, 'brass', p0, pMid, 0.013 * s, 0.012 * s, 4);
      r.limb(`hand_${side}`, 'brass', pMid, pPiv, 0.012 * s, 0.013 * s, 4);

      // Long diverging surgical caliper jaws with hooked inward pincer tips
      const pJawMid = [wp[0] + dir * 0.29 * s, wp[1] + sy * 0.098 * s, wp[2]];
      const pTip = [tipX, wp[1] + sy * 0.048 * s, wp[2] + 0.012 * s];
      r.blade(`weapon_${side}`, 'brass', pPiv, pJawMid, 0.026 * s, 0.011 * s, 0.0);
      r.blade(`weapon_${side}`, 'iron', pJawMid, pTip, 0.020 * s, 0.009 * s, 0.0);
    }
    // Central brass scissor rivet pin
    r.prism(`weapon_${side}`, 'iron', [pivotX, wp[1], wp[2]], 0.020 * s, 0.020 * s, 0.038 * s, 6, [Math.PI * 0.5, 0, 0]);
  }

  // Slender mannequin legs + left thigh oxblood strap
  for (const side of ['l', 'r']) {
    const th = r.pos(`thigh_${side}`);
    const kn = r.pos(`shin_${side}`);
    const ft = r.pos(`foot_${side}`);
    r.limb(`thigh_${side}`, 'linen', th, kn, 0.072 * s, 0.050 * s, 6, waxSkinTint);
    if (side === 'l') {
      r.prism('thigh_l', 'oxblood', [th[0], (th[1] + kn[1]) * 0.55, th[2]], 0.068 * s, 0.066 * s, 0.042 * s, 6);
    }
    r.limb(`shin_${side}`, 'linen', kn, ft, 0.048 * s, 0.032 * s, 6, waxSkinTint);
    r.box(`foot_${side}`, 'linen', [ft[0], ft[1] * 0.45, ft[2] + 0.045 * s], [0.082 * s, 0.054 * s, 0.20 * s], [0, 0, 0], waxSkinTint);
  }

  return r.build();
}

// ---------------------------------------------------------------------------
// 4. Tallow-Crowned Sawbones (Heavy Brute, 2.18 m)
// ---------------------------------------------------------------------------
function buildTallowCrownedSawbones() {
  const r = createHumanoidRig({
    name: 'tallow_crowned_sawbones',
    height: 2.14,
    shoulderWidth: 0.30,
    hipWidth: 0.145,
    upperArmLength: 0.34,
    forearmLength: 0.30,
    torsoHunch: 0.055,
    weakpointParent: 'head',
    weakpointOffset: [0, 0.24, 0.04],
  });
  const s = 2.14 / 1.85;
  const bruteSkinTint = [0.82, 0.80, 0.78];

  const pPelvis = r.pos('pelvis');
  const pSpine = r.pos('spine');
  const pChest = r.pos('chest');
  const pNeck = r.pos('neck');
  const pHead = r.pos('head');

  // Massive broad butcher torso
  r.loft('pelvis', 'oxblood', [
    [pPelvis[1] - 0.10 * s, 0.215 * s, 0.165 * s, 0, 0],
    [pPelvis[1] + 0.09 * s, 0.210 * s, 0.160 * s, 0, 0],
  ], 6);
  r.loft('spine', 'oxblood', [
    [pSpine[1] - 0.11 * s, 0.205 * s, 0.158 * s, 0, pSpine[2]],
    [pChest[1] - 0.05 * s, 0.235 * s, 0.175 * s, 0, pChest[2]],
  ], 6);
  r.loft('chest', 'linen', [
    [pChest[1] - 0.05 * s, 0.232 * s, 0.172 * s, 0, pChest[2]],
    [pChest[1] + 0.14 * s, 0.285 * s, 0.195 * s, 0, pChest[2]],
    [pNeck[1], 0.145 * s, 0.125 * s, 0, pNeck[2]],
  ], 6, true, true, bruteSkinTint);

  // Heavy Oxblood Leather Butcher Apron (bib + wide draped skirt + waist rope/belt + brass buckles)
  r.box('chest', 'oxblood', [0, pChest[1] + 0.05 * s, pChest[2] + 0.178 * s], [0.29 * s, 0.24 * s, 0.042 * s]);
  for (const sx of [-1, 1]) {
    r.ribbon('chest', 'oxblood', [
      [sx * 0.115 * s, pChest[1] + 0.14 * s, pChest[2] + 0.172 * s],
      [sx * 0.115 * s, pNeck[1] + 0.01 * s, pNeck[2] + 0.08 * s],
    ], 0.036 * s, 0.016 * s);
    r.box('chest', 'brass', [sx * 0.115 * s, pChest[1] + 0.14 * s, pChest[2] + 0.195 * s], [0.040 * s, 0.042 * s, 0.022 * s]);
  }
  r.prism('spine', 'dark', [0, pSpine[1] - 0.04 * s, pSpine[2]], 0.220 * s, 0.215 * s, 0.048 * s, 6);
  r.veil('pelvis', 'oxblood', [0, pPelvis[1] + 0.05 * s, 0.135 * s], 0.42 * s, 0.50 * s, 0.62 * s, 0.065 * s);
  r.veil('pelvis', 'oxblood', [0, pPelvis[1] + 0.05 * s, -0.125 * s], 0.40 * s, 0.46 * s, 0.56 * s, 0.055 * s);

  // DRIPPING PALE TALLOW WAX MANTLE over shoulders & upper chest!
  r.loft('chest', 'wax', [
    [pChest[1] + 0.09 * s, 0.295 * s, 0.205 * s, 0, pChest[2]],
    [pChest[1] + 0.17 * s, 0.275 * s, 0.188 * s, 0, pChest[2]],
    [pNeck[1] + 0.01 * s, 0.155 * s, 0.135 * s, 0, pNeck[2]],
  ], 7);
  // Dripping wax stalactites around shoulders & chest
  const dripAngles = [-0.95, -0.55, -0.18, 0.18, 0.55, 0.95, 2.5, -2.5];
  for (let i = 0; i < dripAngles.length; i++) {
    const a = dripAngles[i];
    const len = (0.11 + (i % 3) * 0.045) * s;
    const dx = Math.sin(a) * 0.265 * s;
    const dz = Math.cos(a) * 0.185 * s + pChest[2];
    r.prism('chest', 'wax', [dx, pChest[1] + 0.10 * s - len * 0.45, dz], 0.008 * s, 0.030 * s, len, 4);
  }
  // Shoulder candles (2 per shoulder!)
  for (const sx of [-1, 1]) {
    addCandle(r, 'chest', [sx * 0.23 * s, pChest[1] + 0.16 * s, pChest[2] + 0.02 * s], 0.11 * s, 0.020 * s, 0.048 * s);
    addCandle(r, 'chest', [sx * 0.17 * s, pChest[1] + 0.17 * s, pChest[2] - 0.02 * s], 0.08 * s, 0.017 * s, 0.040 * s);
  }

  // Heavy Neck & Grim Head fused into Dripping Tallow Wax Crown
  r.limb('neck', 'linen', [pNeck[0], pNeck[1] - 0.02 * s, pNeck[2]], [pHead[0], pHead[1] - 0.04 * s, pHead[2]], 0.075 * s, 0.070 * s, 6, bruteSkinTint);
  addDeathMaskHead(r, { mat: 'linen', tint: bruteSkinTint, scale: 1.02, browRidge: true });
  // Wax crown cap & dripping wax fringe over brow
  r.loft('head', 'wax', [
    [pHead[1] + 0.045 * s, 0.112 * s, 0.125 * s, pHead[0], pHead[2]],
    [pHead[1] + 0.125 * s, 0.118 * s, 0.128 * s, pHead[0], pHead[2]],
    [pHead[1] + 0.175 * s, 0.095 * s, 0.102 * s, pHead[0], pHead[2]],
  ], 7);
  // Brass surgical halo ring gripping the wax crown
  r.prism('head', 'brass', [pHead[0], pHead[1] + 0.095 * s, pHead[2]], 0.124 * s, 0.124 * s, 0.026 * s, 7);
  // 3 tall burning tallow candles crowning the head!
  addCandle(r, 'head', [pHead[0], pHead[1] + 0.165 * s, pHead[2] + 0.01 * s], 0.145 * s, 0.026 * s, 0.062 * s);
  addCandle(r, 'head', [pHead[0] - 0.062 * s, pHead[1] + 0.155 * s, pHead[2]], 0.098 * s, 0.020 * s, 0.046 * s);
  addCandle(r, 'head', [pHead[0] + 0.062 * s, pHead[1] + 0.155 * s, pHead[2]], 0.092 * s, 0.019 * s, 0.044 * s);

  // Hulking arms in T-pose
  for (const side of ['l', 'r']) {
    const sh = r.pos(`shoulder_${side}`);
    const ua = r.pos(`upper_arm_${side}`);
    const fa = r.pos(`forearm_${side}`);
    const ha = r.pos(`hand_${side}`);
    const wp = r.pos(`weapon_${side}`);

    r.limb(`shoulder_${side}`, 'wax', sh, ua, 0.105 * s, 0.094 * s, 6);
    r.limb(`upper_arm_${side}`, 'linen', ua, fa, 0.088 * s, 0.072 * s, 6, bruteSkinTint);
    r.limb(`forearm_${side}`, 'linen', fa, ha, 0.072 * s, 0.056 * s, 6, [0.76, 0.64, 0.64]); // blood-stained forearms
    r.limb(`hand_${side}`, 'hide', ha, wp, 0.054 * s, 0.044 * s, 5);
  }

  // HEAVY BONE-SAW CLEAVER in right hand (weapon_r, -X), hanging downward cleanly
  const wR = r.pos('weapon_r');
  // Thick wooden/iron grip extending downward from fist
  r.limb('weapon_r', 'wood', [wR[0] + 0.02 * s, wR[1] + 0.08 * s, wR[2]], [wR[0] - 0.06 * s, wR[1] - 0.16 * s, wR[2] + 0.03 * s], 0.024 * s, 0.022 * s, 5);
  // Broad heavy iron cleaver blade hanging down
  r.box('weapon_r', 'iron', [wR[0] - 0.14 * s, wR[1] - 0.39 * s, wR[2] + 0.05 * s], [0.185 * s, 0.44 * s, 0.024 * s], [0, 0, -0.22]);
  // Tarnished brass heavy spine frame
  r.box('weapon_r', 'brass', [wR[0] - 0.06 * s, wR[1] - 0.37 * s, wR[2] + 0.05 * s], [0.038 * s, 0.46 * s, 0.036 * s], [0, 0, -0.22]);
  // Jagged bone-saw teeth along outer/leading edge
  for (let i = 0; i < 6; i++) {
    const t = i / 5;
    const tx = wR[0] - (0.19 + t * 0.08) * s;
    const ty = wR[1] - (0.24 + t * 0.34) * s;
    r.prism('weapon_r', 'bone', [tx, ty, wR[2] + 0.05 * s], 0.004 * s, 0.022 * s, 0.044 * s, 4, [0, 0, Math.PI * 0.5 - 0.22]);
  }

  // Heavy butcher legs & dark leather boots
  for (const side of ['l', 'r']) {
    const th = r.pos(`thigh_${side}`);
    const kn = r.pos(`shin_${side}`);
    const ft = r.pos(`foot_${side}`);
    r.limb(`thigh_${side}`, 'dark', th, kn, 0.115 * s, 0.088 * s, 6);
    r.limb(`shin_${side}`, 'hide', kn, ft, 0.084 * s, 0.068 * s, 6);
    r.prism(`shin_${side}`, 'hide', [kn[0], kn[1] - 0.05 * s, kn[2]], 0.092 * s, 0.098 * s, 0.065 * s, 6); // boot cuff
    r.box(`foot_${side}`, 'dark', [ft[0], ft[1] * 0.52, ft[2] + 0.05 * s], [0.128 * s, 0.085 * s, 0.26 * s]);
  }

  return r.build();
}

// ---------------------------------------------------------------------------
// 5. The Anatomical Venus (Boss, ~2.25 m + tall wax crown)
// ---------------------------------------------------------------------------
function buildAnatomicalVenus() {
  const r = createHumanoidRig({
    name: 'anatomical_venus',
    height: 2.24,
    shoulderWidth: 0.22,
    hipWidth: 0.115,
    upperArmLength: 0.33,
    forearmLength: 0.31,
    torsoHunch: 0.012,
    weakpointParent: 'chest',
    weakpointOffset: [0, 0.02, 0.145],
  });
  const s = 2.24 / 1.85;

  const pPelvis = r.pos('pelvis');
  const pSpine = r.pos('spine');
  const pChest = r.pos('chest');
  const pNeck = r.pos('neck');
  const pHead = r.pos('head');

  // Regal hourglass torso shell (bone/porcelain outer rim + hollow dark back)
  r.loft('pelvis', 'velvet', [
    [pPelvis[1] - 0.08 * s, 0.155 * s, 0.115 * s, 0, 0],
    [pPelvis[1] + 0.08 * s, 0.140 * s, 0.105 * s, 0, 0],
  ], 6);
  r.loft('spine', 'porcelain', [
    [pSpine[1] - 0.09 * s, 0.125 * s, 0.098 * s, 0, pSpine[2] - 0.01 * s],
    [pChest[1] - 0.05 * s, 0.158 * s, 0.118 * s, 0, pChest[2] - 0.01 * s],
  ], 6);
  r.loft('chest', 'porcelain', [
    [pChest[1] - 0.05 * s, 0.158 * s, 0.118 * s, 0, pChest[2] - 0.01 * s],
    [pChest[1] + 0.14 * s, 0.198 * s, 0.130 * s, 0, pChest[2] - 0.01 * s],
    [pNeck[1], 0.096 * s, 0.082 * s, 0, pNeck[2]],
  ], 6);

  // BACKLIT GLOWING THORACIC CAVITY & VITALS WEAKPOINT (membrane + ember!)
  // Recessed dark frame border
  r.box('chest', 'dark', [0, pChest[1] - 0.01 * s, pChest[2] + 0.095 * s], [0.22 * s, 0.34 * s, 0.05 * s]);
  // Glowing amber-backlit organ core (heart, stomach, viscera lobes)
  r.loft('chest', 'ember', [
    [pSpine[1] - 0.04 * s, 0.072 * s, 0.045 * s, 0, pChest[2] + 0.105 * s],
    [pChest[1] - 0.01 * s, 0.098 * s, 0.062 * s, 0, pChest[2] + 0.112 * s],
    [pChest[1] + 0.10 * s, 0.086 * s, 0.052 * s, 0, pChest[2] + 0.106 * s],
  ], 6, true, true, [1.15, 1.05, 0.92]);
  // Pulsing membrane vital lobes & central bone sternum + backlit ribs inside cavity
  r.prism('chest', 'membrane', [0.025 * s, pChest[1] + 0.055 * s, pChest[2] + 0.132 * s], 0.046 * s, 0.036 * s, 0.078 * s, 6, [0, 0, 0.25], [1.15, 0.95, 0.85]);
  r.prism('chest', 'ember', [-0.025 * s, pChest[1] - 0.045 * s, pChest[2] + 0.130 * s], 0.052 * s, 0.044 * s, 0.075 * s, 6, [0, 0, -0.2], [1.15, 1.05, 0.9]);
  r.box('chest', 'bone', [0, pChest[1] + 0.05 * s, pChest[2] + 0.146 * s], [0.026 * s, 0.16 * s, 0.018 * s]);
  for (let i = 0; i < 4; i++) {
    const ry = pChest[1] - 0.01 * s + i * 0.038 * s;
    for (const sx of [-1, 1]) {
      r.limb('chest', 'bone', [sx * 0.015 * s, ry, pChest[2] + 0.148 * s], [sx * 0.108 * s, ry - 0.01 * s, pChest[2] + 0.118 * s], 0.010 * s, 0.009 * s, 4);
    }
  }

  // ICONIC HINGED BRASS THORACIC RIB-DOORS SWUNG WIDE OPEN (left & right wings!)
  for (const sx of [-1, 1]) {
    const hingeX = sx * 0.135 * s;
    const hingeZ = pChest[2] + 0.125 * s;
    const outerX = sx * 0.355 * s;
    const outerZ = pChest[2] + 0.185 * s;
    const yBot = pChest[1] - 0.14 * s;
    const yTop = pChest[1] + 0.16 * s;

    // Vertical brass hinge post & knuckles
    r.limb('chest', 'brass', [hingeX, yBot, hingeZ], [hingeX, yTop, hingeZ], 0.016 * s, 0.016 * s, 5);
    // Curved outer brass door frame (3 segments for arched wing contour)
    const pBotOut = [outerX - sx * 0.04 * s, yBot + 0.02 * s, outerZ - 0.01 * s];
    const pMidOut = [outerX, (yBot + yTop) * 0.5, outerZ];
    const pTopOut = [outerX - sx * 0.03 * s, yTop - 0.01 * s, outerZ - 0.01 * s];
    r.limb('chest', 'brass', [hingeX, yBot, hingeZ], pBotOut, 0.015 * s, 0.015 * s, 4);
    r.limb('chest', 'brass', pBotOut, pMidOut, 0.016 * s, 0.016 * s, 4);
    r.limb('chest', 'brass', pMidOut, pTopOut, 0.016 * s, 0.015 * s, 4);
    r.limb('chest', 'brass', pTopOut, [hingeX, yTop, hingeZ], 0.015 * s, 0.015 * s, 4);

    // 5 horizontal curved brass rib bars across each open door (strong negative space!)
    for (let k = 0; k < 5; k++) {
      const f = (k + 0.6) / 5.4;
      const ry = yBot + f * (yTop - yBot);
      const bow = Math.sin(f * Math.PI);
      const rxOut = hingeX + sx * (0.175 + 0.042 * bow) * s;
      const rzOut = hingeZ + (0.048 + 0.014 * bow) * s;
      r.limb('chest', 'brass', [hingeX, ry, hingeZ], [rxOut, ry + 0.012 * s, rzOut], 0.011 * s, 0.010 * s, 4);
    }
  }

  // Cascading Oxblood Velvet Floor-Length Robe & Mantle (with front slit revealing flayed leg)
  // Draped mantle across shoulders & back
  r.veil('chest', 'oxblood', [0, pNeck[1] + 0.02 * s, pChest[2] - 0.12 * s], 0.44 * s, 0.64 * s, 1.38 * s, 0.08 * s);
  // Left & right flowing velvet skirt panels from waist to floor
  for (const sx of [-1, 1]) {
    r.veil('pelvis', 'oxblood', [sx * 0.155 * s, pPelvis[1] + 0.05 * s, 0.03 * s], 0.22 * s, 0.36 * s, pPelvis[1] + 0.01 * s, 0.12 * s);
  }
  // Dripping tallow wax collar trim along velvet shoulders
  for (const sx of [-1, 1]) {
    r.prism('chest', 'wax', [sx * 0.16 * s, pNeck[1] - 0.02 * s, pChest[2] + 0.04 * s], 0.055 * s, 0.048 * s, 0.07 * s, 5);
  }

  // Flayed neck, serene porcelain face, oxblood velvet hood & tall wax-candle crown
  r.limb('neck', 'tissue', [pNeck[0], pNeck[1] - 0.02 * s, pNeck[2]], [pHead[0], pHead[1] - 0.04 * s, pHead[2]], 0.048 * s, 0.042 * s, 6);
  addDeathMaskHead(r, { mat: 'porcelain', tint: [1.0, 0.98, 0.95], scale: 0.96, browRidge: false });

  // Oxblood velvet hood framing sides & back of head
  r.loft('head', 'velvet', [
    [pHead[1] - 0.10 * s, 0.135 * s, 0.110 * s, pHead[0], pHead[2] - 0.045 * s],
    [pHead[1] + 0.04 * s, 0.122 * s, 0.115 * s, pHead[0], pHead[2] - 0.035 * s],
    [pHead[1] + 0.16 * s, 0.095 * s, 0.095 * s, pHead[0], pHead[2] - 0.020 * s],
  ], 6);

  // Ornate tarnished brass circlet + tall dripping tallow wax crown!
  r.prism('head', 'brass', [pHead[0], pHead[1] + 0.115 * s, pHead[2] + 0.005 * s], 0.106 * s, 0.112 * s, 0.048 * s, 7);
  r.loft('head', 'wax', [
    [pHead[1] + 0.125 * s, 0.108 * s, 0.112 * s, pHead[0], pHead[2]],
    [pHead[1] + 0.210 * s, 0.096 * s, 0.100 * s, pHead[0], pHead[2]],
    [pHead[1] + 0.265 * s, 0.064 * s, 0.068 * s, pHead[0], pHead[2]],
  ], 7);
  addCandle(r, 'head', [pHead[0], pHead[1] + 0.245 * s, pHead[2] + 0.01 * s], 0.10 * s, 0.020 * s, 0.052 * s);
  addCandle(r, 'head', [pHead[0] - 0.055 * s, pHead[1] + 0.22 * s, pHead[2] + 0.02 * s], 0.065 * s, 0.016 * s, 0.038 * s);
  addCandle(r, 'head', [pHead[0] + 0.055 * s, pHead[1] + 0.22 * s, pHead[2] + 0.02 * s], 0.065 * s, 0.016 * s, 0.038 * s);

  // Long graceful articulated arms with porcelain/tissue panels, brass ball-joints & surgical needles
  for (const side of ['l', 'r']) {
    const dir = side === 'l' ? 1 : -1;
    const sh = r.pos(`shoulder_${side}`);
    const ua = r.pos(`upper_arm_${side}`);
    const fa = r.pos(`forearm_${side}`);
    const ha = r.pos(`hand_${side}`);
    const wp = r.pos(`weapon_${side}`);

    r.limb(`shoulder_${side}`, 'oxblood', sh, ua, 0.068 * s, 0.056 * s, 6);
    addBrassHinge(r, `upper_arm_${side}`, ua, 0.040 * s);
    r.limb(`upper_arm_${side}`, 'tissue', ua, fa, 0.048 * s, 0.038 * s, 6);
    addBrassHinge(r, `forearm_${side}`, fa, 0.034 * s);
    r.limb(`forearm_${side}`, 'porcelain', fa, ha, 0.040 * s, 0.028 * s, 6);
    r.limb(`hand_${side}`, 'porcelain', ha, wp, 0.028 * s, 0.018 * s, 5);
    // Long concealed brass surgical needle stiletto extending from hand
    r.blade(`weapon_${side}`, 'brass', [wp[0], wp[1], wp[2]], [wp[0] + dir * 0.34 * s, wp[1] - 0.02 * s, wp[2] + 0.02 * s], 0.024 * s, 0.008 * s, 0.0);
  }

  // Exposed anatomical legs beneath velvet robe slit
  for (const side of ['l', 'r']) {
    const th = r.pos(`thigh_${side}`);
    const kn = r.pos(`shin_${side}`);
    const ft = r.pos(`foot_${side}`);
    r.limb(`thigh_${side}`, 'tissue', th, kn, 0.074 * s, 0.052 * s, 6);
    r.prism(`shin_${side}`, 'brass', [kn[0], kn[1], kn[2] + 0.036 * s], 0.032 * s, 0.028 * s, 0.026 * s, 6, [Math.PI * 0.5, 0, 0]);
    r.limb(`shin_${side}`, 'tissue', kn, ft, 0.050 * s, 0.034 * s, 6);
    r.box(`foot_${side}`, 'porcelain', [ft[0], ft[1] * 0.45, ft[2] + 0.045 * s], [0.082 * s, 0.052 * s, 0.20 * s]);
  }

  return r.build();
}

// ---------------------------------------------------------------------------
// Export All 5 Waxwork Anatomists
// ---------------------------------------------------------------------------
const ROSTER = [
  { slug: 'articulated_ecorche',    style: 'skirmisher', hunch: 0.14, build: buildArticulatedEcorche },
  { slug: 'specimen_jar_injector',  style: 'ranged',     hunch: 0.10, build: buildSpecimenJarInjector },
  { slug: 'caliper_limb_dissector', style: 'duelist',    hunch: 0.04, build: buildCaliperLimbDissector },
  { slug: 'tallow_crowned_sawbones',style: 'brute',      hunch: 0.12, build: buildTallowCrownedSawbones },
  { slug: 'anatomical_venus',       style: 'boss',       hunch: 0.02, build: buildAnatomicalVenus },
];

async function main() {
  for (const entry of ROSTER) {
    const built = entry.build();
    const res = await exportEnemyPair(built, OUT_DIR, entry.slug, {
      style: entry.style,
      hunch: entry.hunch,
    });
    const sz = built.bounds.size.map((v) => v.toFixed(2)).join('×');
    console.log(`[ok] ${entry.slug.padEnd(24)} | ${String(built.triangles).padStart(4)} tris | ${built.bones.length} joints | bounds ${sz} m | ${res.glbPath}`);
  }
}

main().catch((err) => {
  console.error(err);
  process.exit(1);
});
