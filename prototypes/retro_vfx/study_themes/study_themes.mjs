/**
 * study_themes.mjs — Animated Sega Saturn / Sega Dreamcast / PSX Elemental FX
 * for all Six Night Studies in Vesper Ossuary.
 *
 * Exports:
 *   STUDY_FX_IDS
 *   STUDY_FX_CATALOG
 *   createStudyFX(studyId, options?) -> THREE.Group
 *   updateStudyFX(fx, dt, t)
 *   triggerStudyBurst(fx, intensity?)
 *
 * All materials use crisp 64x64 Bayer-dithered CanvasTextures with THREE.NearestFilter,
 * flat-faceted angular geometry (ZERO smooth spheres), and additive/dithered motion.
 */
import * as THREE from 'three';

export const STUDY_FX_IDS = [
  '01_the_ninth_caisson',
  '02_meridian_of_needles',
  '03_orchard_of_the_second_mouth',
  '04_the_glaze_debt',
  '05_the_velvet_sleep',
  '06_the_carbon_parish',
];

export const STUDY_FX_CATALOG = {
  '01_the_ninth_caisson': {
    id: 'fx_01_caisson_brine_vent',
    name: 'Caisson Brine Vent',
    glb: '../study_themes/glb/fx_01_caisson_brine_vent.glb',
    texture: '../study_themes/textures/fx_01_caisson_brine.png',
    primary: 0x5cc4b8,
    accent: 0xdfb252,
    dark: 0x13282a,
  },
  '02_meridian_of_needles': {
    id: 'fx_02_meridian_aurora_arc',
    name: 'Meridian Aurora Arc',
    glb: '../study_themes/glb/fx_02_meridian_aurora_arc.glb',
    texture: '../study_themes/textures/fx_02_meridian_aurora.png',
    primary: 0xaadcf5,
    accent: 0xd9363b,
    dark: 0x162240,
  },
  '03_orchard_of_the_second_mouth': {
    id: 'fx_03_orchard_dental_spore',
    name: 'Orchard Dental Spore',
    glb: '../study_themes/glb/fx_03_orchard_dental_spore.glb',
    texture: '../study_themes/textures/fx_03_orchard_spore.png',
    primary: 0xaea854,
    accent: 0xd86b28,
    dark: 0x4a2438,
  },
  '04_the_glaze_debt': {
    id: 'fx_04_glaze_kiln_shatter',
    name: 'Glaze Kiln Shatter',
    glb: '../study_themes/glb/fx_04_glaze_kiln_shatter.glb',
    texture: '../study_themes/textures/fx_04_glaze_kiln.png',
    primary: 0xff9b3d,
    accent: 0xf6ebd2,
    dark: 0x2b1713,
  },
  '05_the_velvet_sleep': {
    id: 'fx_05_velvet_stage_moth',
    name: 'Velvet Stage Moth',
    glb: '../study_themes/glb/fx_05_velvet_stage_moth.glb',
    texture: '../study_themes/textures/fx_05_velvet_moth.png',
    primary: 0xc9af72,
    accent: 0x6b1c2a,
    dark: 0x220c12,
  },
  '06_the_carbon_parish': {
    id: 'fx_06_carbon_ink_duplication',
    name: 'Carbon Ink Duplication',
    glb: '../study_themes/glb/fx_06_carbon_ink_duplication.glb',
    texture: '../study_themes/textures/fx_06_carbon_ink.png',
    primary: 0xd6cfc0,
    accent: 0xcf2b24,
    dark: 0x101114,
  },
};

const BAYER4 = [
  [0, 8, 2, 10],
  [12, 4, 14, 6],
  [3, 11, 1, 9],
  [15, 7, 13, 5],
];

const _texCache = new Map();

function makeRetroParticleTexture(kind, primaryHex, accentHex) {
  const key = `${kind}_${primaryHex}_${accentHex}`;
  if (_texCache.has(key)) return _texCache.get(key);

  const size = 64;
  if (typeof document === 'undefined') {
    const tex = new THREE.DataTexture(new Uint8Array([255, 255, 255, 255]), 1, 1);
    tex.magFilter = THREE.NearestFilter;
    tex.minFilter = THREE.NearestFilter;
    tex.needsUpdate = true;
    _texCache.set(key, tex);
    return tex;
  }

  const canvas = document.createElement('canvas');
  canvas.width = size;
  canvas.height = size;
  const ctx = canvas.getContext('2d');
  const img = ctx.createImageData(size, size);
  const c1 = new THREE.Color(primaryHex);
  const c2 = new THREE.Color(accentHex);

  for (let y = 0; y < size; y++) {
    for (let x = 0; x < size; x++) {
      const u = (x / (size - 1)) * 2 - 1;
      const v = (y / (size - 1)) * 2 - 1;
      let alpha = 0;
      let mix = 0;

      if (kind === 'steam' || kind === 'spore') {
        const d = Math.abs(u) * 0.72 + Math.abs(v) * 0.72 + Math.max(Math.abs(u), Math.abs(v)) * 0.45;
        alpha = Math.max(0, 1 - d);
        mix = ((x * 7 + y * 13) % 19) / 19;
      } else if (kind === 'bolt') {
        const zig = Math.sin(v * 9.5) * 0.24;
        alpha = Math.max(0, 1 - Math.abs(u - zig) * 3.8);
        mix = Math.abs(u - zig) < 0.08 ? 1 : 0.2;
      } else if (kind === 'beam') {
        const edge = 1 - Math.abs(u);
        const fade = Math.max(0, 1 - (v + 1) * 0.48);
        const stripe = ((x + y * 2) % 8) < 2 ? 0.25 : 0;
        alpha = Math.max(0, edge * fade * 0.85 + stripe * edge * 0.3);
        mix = fade;
      } else {
        // shard / ink / ember diamond
        const d = Math.abs(u) + Math.abs(v);
        alpha = Math.max(0, 1 - d);
        mix = d < 0.45 ? 1 : 0.25;
      }

      const b = BAYER4[y & 3][x & 3] / 16.0;
      const on = alpha > b * 0.92;
      const idx = (y * size + x) * 4;
      const r = c1.r * (1 - mix) + c2.r * mix;
      const g = c1.g * (1 - mix) + c2.g * mix;
      const bl = c1.b * (1 - mix) + c2.b * mix;
      img.data[idx] = Math.round(r * 255);
      img.data[idx + 1] = Math.round(g * 255);
      img.data[idx + 2] = Math.round(bl * 255);
      img.data[idx + 3] = on ? 235 : 0;
    }
  }
  ctx.putImageData(img, 0, 0);

  const tex = new THREE.CanvasTexture(canvas);
  tex.magFilter = THREE.NearestFilter;
  tex.minFilter = THREE.NearestFilter;
  tex.generateMipmaps = false;
  tex.needsUpdate = true;
  _texCache.set(key, tex);
  return tex;
}

function makeMat(tex, color, additive = true, opacity = 0.92) {
  return new THREE.MeshBasicMaterial({
    map: tex,
    color,
    transparent: true,
    opacity,
    alphaTest: 0.25,
    side: THREE.DoubleSide,
    depthWrite: false,
    blending: additive ? THREE.AdditiveBlending : THREE.NormalBlending,
  });
}

function makeSolidFacetMat(color) {
  return new THREE.MeshLambertMaterial({
    color,
    flatShading: true,
    side: THREE.DoubleSide,
  });
}

function normalizeStudyId(studyId) {
  if (STUDY_FX_CATALOG[studyId]) return studyId;
  const match = STUDY_FX_IDS.find((id) => id.includes(String(studyId || '').toLowerCase()));
  return match || '01_the_ninth_caisson';
}

/**
 * Create an animated retro Saturn/Dreamcast/PSX elemental FX group for a given Night Study.
 * @param {string} studyId - e.g. '01_the_ninth_caisson' .. '06_the_carbon_parish'
 * @param {object} [options] - { scale?: number, mode?: 'psx' | 'saturn' | 'dreamcast' }
 * @returns {THREE.Group}
 */
export function createStudyFX(studyId, options = {}) {
  const sid = normalizeStudyId(studyId);
  const spec = STUDY_FX_CATALOG[sid];
  const scale = options.scale ?? 1.0;
  const mode = options.mode ?? 'saturn';

  const group = new THREE.Group();
  group.name = spec.id;
  group.scale.setScalar(scale);

  const particles = [];
  const additive = mode !== 'psx';

  if (sid === '01_the_ninth_caisson') {
    const steamTex = makeRetroParticleTexture('steam', spec.primary, spec.accent);
    const jetMat = makeMat(steamTex, spec.primary, additive, 0.85);
    const shardMat = makeSolidFacetMat(spec.primary);
    const sparkMat = makeSolidFacetMat(spec.accent);

    // 3 tiered angular 5-sided steam cones
    for (let i = 0; i < 3; i++) {
      const mesh = new THREE.Mesh(new THREE.CylinderGeometry(0.18 + i * 0.1, 0.08 + i * 0.04, 0.55, 5, 1, true), jetMat);
      mesh.position.y = 0.35 + i * 0.36;
      mesh.userData = { role: 'plume', idx: i, baseY: mesh.position.y };
      group.add(mesh);
      particles.push(mesh);
    }
    // 10 diamond bubble-shards & valve sparks
    for (let i = 0; i < 10; i++) {
      const isSpark = i >= 6;
      const geo = isSpark ? new THREE.ConeGeometry(0.024, 0.22, 3) : new THREE.OctahedronGeometry(0.065, 0);
      const m = new THREE.Mesh(geo, isSpark ? sparkMat : shardMat);
      m.userData = { role: isSpark ? 'spark' : 'bubble', phase: (i / 10) * Math.PI * 2, radius: 0.28 + (i % 3) * 0.14 };
      group.add(m);
      particles.push(m);
    }
  } else if (sid === '02_meridian_of_needles') {
    const boltTex = makeRetroParticleTexture('bolt', spec.primary, spec.accent);
    const boltMat = makeMat(boltTex, 0xffffff, true, 0.95);
    const ironMat = makeSolidFacetMat(0x526478);
    const redMat = makeSolidFacetMat(spec.accent);

    // 4 vertical crossed jagged aurora-lightning cards
    for (let i = 0; i < 4; i++) {
      const m = new THREE.Mesh(new THREE.PlaneGeometry(0.45, 1.35), boltMat);
      m.position.y = 0.82;
      m.rotation.y = (i / 4) * Math.PI;
      m.userData = { role: 'bolt', idx: i };
      group.add(m);
      particles.push(m);
    }
    // Spinning crimson compass needle
    const needle = new THREE.Mesh(new THREE.OctahedronGeometry(0.14, 0), redMat);
    needle.scale.set(0.32, 2.2, 0.22);
    needle.position.y = 0.95;
    needle.userData = { role: 'needle' };
    group.add(needle);
    particles.push(needle);

    // 10 orbiting iron-filing shards
    for (let i = 0; i < 10; i++) {
      const m = new THREE.Mesh(new THREE.ConeGeometry(0.02, 0.14, 3), ironMat);
      m.userData = { role: 'filing', phase: (i / 10) * Math.PI * 2, radius: 0.42 + (i % 3) * 0.14, yOff: 0.28 + (i % 5) * 0.22 };
      group.add(m);
      particles.push(m);
    }
  } else if (sid === '03_orchard_of_the_second_mouth') {
    const sporeTex = makeRetroParticleTexture('spore', spec.primary, spec.accent);
    const cloudMat = makeMat(sporeTex, spec.primary, false, 0.88);
    const toothMat = makeSolidFacetMat(0xded4af);
    const sapMat = makeSolidFacetMat(spec.dark);

    for (let i = 0; i < 6; i++) {
      const m = new THREE.Mesh(new THREE.CircleGeometry(0.28, 6), cloudMat);
      m.userData = { role: 'spore_card', phase: (i / 6) * Math.PI * 2, radius: 0.22 + (i % 2) * 0.16 };
      group.add(m);
      particles.push(m);
    }
    for (let i = 0; i < 10; i++) {
      const isSap = i >= 6;
      const geo = isSap ? new THREE.ConeGeometry(0.03, 0.18, 3) : new THREE.CylinderGeometry(0.036, 0.018, 0.07, 4);
      const m = new THREE.Mesh(geo, isSap ? sapMat : toothMat);
      m.userData = { role: isSap ? 'sap' : 'tooth', phase: (i / 10) * Math.PI * 2, radius: 0.34 + (i % 3) * 0.14 };
      group.add(m);
      particles.push(m);
    }
  } else if (sid === '04_the_glaze_debt') {
    const emberTex = makeRetroParticleTexture('shard', spec.primary, spec.accent);
    const emberMat = makeMat(emberTex, spec.primary, true, 0.95);
    const porcMat = makeSolidFacetMat(0xdcd4c4);

    // Radiating white-hot ember spikes
    for (let i = 0; i < 8; i++) {
      const m = new THREE.Mesh(new THREE.ConeGeometry(0.045, 0.48, 4), emberMat);
      m.userData = { role: 'ember', phase: (i / 8) * Math.PI * 2, elev: 0.25 + (i % 3) * 0.32 };
      group.add(m);
      particles.push(m);
    }
    // 10 erupting cracked porcelain shards
    for (let i = 0; i < 10; i++) {
      const m = new THREE.Mesh(new THREE.BoxGeometry(0.14, 0.18, 0.022), porcMat);
      m.userData = { role: 'porcelain', phase: (i / 10) * Math.PI * 2, radius: 0.36 + (i % 3) * 0.18 };
      group.add(m);
      particles.push(m);
    }
  } else if (sid === '05_the_velvet_sleep') {
    const beamTex = makeRetroParticleTexture('beam', spec.primary, spec.accent);
    const beamMat = makeMat(beamTex, spec.primary, true, 0.55);
    const velvetMat = makeSolidFacetMat(spec.accent);
    const mothMat = makeSolidFacetMat(spec.primary);

    // 6-sided volumetric theatre spotlight cone
    const cone = new THREE.Mesh(new THREE.CylinderGeometry(0.16, 0.62, 1.75, 6, 1, true), beamMat);
    cone.position.y = 0.92;
    cone.userData = { role: 'spotlight' };
    group.add(cone);
    particles.push(cone);

    // 10 fluttering velvet ash & angular moth wings
    for (let i = 0; i < 10; i++) {
      const isMoth = i < 6;
      const geo = isMoth ? new THREE.PlaneGeometry(0.22, 0.14) : new THREE.PlaneGeometry(0.12, 0.32);
      const m = new THREE.Mesh(geo, isMoth ? mothMat : velvetMat);
      m.userData = { role: isMoth ? 'moth' : 'ash', phase: (i / 10) * Math.PI * 2, radius: 0.32 + (i % 3) * 0.16 };
      group.add(m);
      particles.push(m);
    }
  } else {
    // 06_the_carbon_parish
    const inkTex = makeRetroParticleTexture('shard', spec.dark, spec.primary);
    const slashMat = makeMat(inkTex, spec.primary, false, 0.90);
    const paperMat = makeSolidFacetMat(0xd8d2c2);
    const waxMat = makeSolidFacetMat(spec.accent);

    // Sweeping angular soot-ink crescent ring
    const slash = new THREE.Mesh(new THREE.RingGeometry(0.38, 0.64, 7, 1, -0.4, Math.PI * 1.25), slashMat);
    slash.position.y = 0.88;
    slash.userData = { role: 'slash' };
    group.add(slash);
    particles.push(slash);

    // Fluttering carbon paper slips + wax seal shards
    for (let i = 0; i < 12; i++) {
      const isWax = i >= 8;
      const geo = isWax ? new THREE.OctahedronGeometry(0.055, 0) : new THREE.PlaneGeometry(0.18, 0.24);
      const m = new THREE.Mesh(geo, isWax ? waxMat : paperMat);
      m.userData = { role: isWax ? 'wax' : 'paper', phase: (i / 12) * Math.PI * 2, radius: 0.32 + (i % 3) * 0.18 };
      group.add(m);
      particles.push(m);
    }
  }

  group.userData = {
    studyId: sid,
    mode,
    particles,
    burst: 0.0,
    elapsed: 0.0,
  };
  updateStudyFX(group, 0.016, 0.0);
  return group;
}

/**
 * Trigger a 100-BPM accent burst on an active study FX group.
 * @param {THREE.Group} fx
 * @param {number} [intensity=1.0]
 */
export function triggerStudyBurst(fx, intensity = 1.0) {
  if (fx && fx.userData) {
    fx.userData.burst = Math.min(1.8, Math.max(fx.userData.burst || 0, intensity));
  }
}

/**
 * Advance animated retro elemental FX motion.
 * @param {THREE.Group} fx
 * @param {number} dt - frame delta seconds
 * @param {number} [t] - optional total elapsed seconds
 */
export function updateStudyFX(fx, dt, t) {
  if (!fx || !fx.userData || !fx.userData.particles) return;
  const ud = fx.userData;
  ud.elapsed = typeof t === 'number' ? t : (ud.elapsed || 0) + dt;
  ud.burst = Math.max(0, (ud.burst || 0) - dt * 2.4);

  const time = ud.elapsed;
  const boost = 1.0 + ud.burst * 0.65;
  // Subtle Saturn/PSX 20fps stepped feel when in PSX mode
  const animT = ud.mode === 'psx' ? Math.floor(time * 20) / 20 : time;

  for (const p of ud.particles) {
    const role = p.userData.role;
    const ph = p.userData.phase || 0;
    const rad = (p.userData.radius || 0.35) * boost;

    if (role === 'plume') {
      const idx = p.userData.idx;
      const pulse = ((animT * 1.6 + idx * 0.33) % 1.0);
      p.position.y = 0.22 + pulse * 1.15;
      p.rotation.y = animT * (1.8 + idx * 0.5);
      const s = (0.75 + pulse * 0.65) * boost;
      p.scale.set(s, 0.9 + pulse * 0.3, s);
    } else if (role === 'bubble' || role === 'spark') {
      const cyc = (animT * (role === 'spark' ? 2.2 : 1.1) + ph / (Math.PI * 2)) % 1.0;
      const a = ph + animT * 1.4;
      p.position.set(Math.cos(a) * rad * (0.6 + cyc * 0.7), 0.25 + cyc * 1.25, Math.sin(a) * rad * (0.6 + cyc * 0.7));
      p.rotation.set(animT * 3 + ph, animT * 2, ph);
    } else if (role === 'bolt') {
      const idx = p.userData.idx;
      p.rotation.y = (idx / 4) * Math.PI + animT * 2.8;
      const flicker = ((Math.floor(animT * 24) + idx) % 3) === 0 ? 1.15 * boost : 0.72;
      p.scale.set(flicker, 0.92 + 0.15 * Math.sin(animT * 14 + idx), 1);
    } else if (role === 'needle') {
      p.rotation.y = animT * 3.2;
      p.rotation.z = Math.sin(animT * 5.0) * 0.25;
      p.position.y = 0.92 + Math.sin(animT * 3.0) * 0.08;
    } else if (role === 'filing') {
      const a = ph + animT * 2.6;
      p.position.set(Math.cos(a) * rad, p.userData.yOff + Math.sin(animT * 3 + ph) * 0.08, Math.sin(a) * rad);
      p.rotation.set(0.4, -a, Math.PI * 0.5);
    } else if (role === 'spore_card') {
      const cyc = (animT * 0.65 + ph / (Math.PI * 2)) % 1.0;
      const a = ph + animT * 0.7;
      p.position.set(Math.cos(a) * rad, 0.28 + cyc * 1.15, Math.sin(a) * rad);
      p.rotation.y = a + animT * 0.9;
      const s = (0.7 + Math.sin(cyc * Math.PI) * 0.6) * boost;
      p.scale.setScalar(s);
    } else if (role === 'tooth' || role === 'sap') {
      const cyc = (animT * 0.95 + ph / (Math.PI * 2)) % 1.0;
      const a = ph - animT * 0.8;
      p.position.set(Math.cos(a) * rad, 1.38 - cyc * 1.18, Math.sin(a) * rad);
      p.rotation.set(animT * 3.4 + ph, animT * 2.2, ph);
    } else if (role === 'ember' || role === 'porcelain') {
      const cyc = (animT * (role === 'ember' ? 1.5 : 1.0) + ph / (Math.PI * 2)) % 1.0;
      const dist = (0.14 + cyc * 0.72) * boost;
      const a = ph + animT * 0.6;
      p.position.set(Math.cos(a) * dist, 0.58 + Math.sin(cyc * Math.PI) * 0.68 - cyc * 0.22, Math.sin(a) * dist);
      p.rotation.set(animT * 4 + ph, a, animT * 3);
      p.scale.setScalar(Math.max(0.15, 1.0 - cyc * 0.65));
    } else if (role === 'spotlight') {
      p.rotation.z = Math.sin(animT * 0.9) * 0.14;
      p.rotation.x = Math.cos(animT * 0.7) * 0.08;
      p.rotation.y = animT * 0.35;
    } else if (role === 'moth' || role === 'ash') {
      const a = ph + animT * (role === 'moth' ? 1.8 : 0.7);
      const y = role === 'moth'
        ? 0.55 + 0.45 * Math.sin(animT * 2.2 + ph)
        : 1.45 - ((animT * 0.45 + ph / (Math.PI * 2)) % 1.0) * 1.25;
      p.position.set(Math.cos(a) * rad, y, Math.sin(a) * rad);
      p.rotation.set(Math.sin(animT * 10 + ph) * 0.55, -a, Math.cos(animT * 6 + ph) * 0.3);
    } else if (role === 'slash') {
      p.rotation.z = animT * 3.8;
      p.rotation.x = Math.sin(animT * 1.9) * 0.45;
      p.scale.setScalar(0.92 + ud.burst * 0.35);
    } else if (role === 'paper' || role === 'wax') {
      const cyc = (animT * 0.85 + ph / (Math.PI * 2)) % 1.0;
      const a = ph + animT * 1.1;
      p.position.set(Math.cos(a) * rad * (0.7 + cyc * 0.5), 1.25 - cyc * 1.05, Math.sin(a) * rad * (0.7 + cyc * 0.5));
      p.rotation.set(animT * 2.8 + ph, animT * 3.6, Math.sin(animT * 5 + ph) * 0.6);
    }
  }
}
