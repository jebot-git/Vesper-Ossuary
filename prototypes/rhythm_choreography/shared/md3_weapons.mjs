/**
 * Shared CC0 MD3 v15 (IDP3) + TGA Weapon Loader & Multi-Frame Animator
 * for Vesper Ossuary Rhythm Choreography Prototypes (01-06 + Showcase).
 *
 * - Zero CDN dependencies (uses vendored Three.js module).
 * - Parses MD3 v15 binary including multi-frame vertex animation (smooth linear
 *   vertex/normal interpolation) and MD3 tags (tag_grip, tag_muzzle, tag_cylinder,
 *   tag_lever, tag_support_grip).
 * - Decodes 24-bit and 32-bit uncompressed (and RLE type 10) TGA skins into
 *   THREE.DataTexture with THREE.NearestFilter and proper origin handling.
 * - Maps MD3 weapon space (+X forward, +Y left, +Z up, 32 units/m) into Three.js
 *   hand space (-Z forward, +Y up, +X right, metres) via a proper orthonormal
 *   rotation on the weapon root.
 */

import * as THREE from '../../../tools/three_rhythm/node_modules/three/build/three.module.js';

export const MD3_UNITS_PER_M = 32.0;
const MD3_XYZ_TO_M = 1.0 / (64.0 * MD3_UNITS_PER_M); // 1 / 2048

// Orthonormal rotation: MD3 (+X fwd, +Y left, +Z up) -> Three.js (-Z fwd, -X left, +Y up)
const MD3_TO_THREE_QUAT = new THREE.Quaternion().setFromRotationMatrix(
  new THREE.Matrix4().set(
    0, -1, 0, 0,
    0,  0, 1, 0,
   -1,  0, 0, 0,
    0,  0, 0, 1
  )
);

export const WEAPON_SETS = [
  {
    id: 'set_01_infirmary_relic',
    shortLabel: '01 · Infirmary Relic',
    title: 'Infirmary Relic (Weathered Iron & Tarnished Brass)',
    palette: 'Weathered iron, tarnished brass, chalky bone, muted oxblood',
  },
  {
    id: 'set_02_sanctum_gilded',
    shortLabel: '02 · Sanctum Gilded',
    title: 'Sanctum Gilded (Votive Gold & Crimson Velvet)',
    palette: 'Gilded brass, liturgical crimson, ivory, cathedral polish',
  },
  {
    id: 'set_03_serrated_ossuary',
    shortLabel: '03 · Serrated Ossuary',
    title: 'Serrated Ossuary (Charred Bone & Oxblood)',
    palette: 'Charred bone, dark iron, dried oxblood, stark contrast',
  },
  {
    id: 'set_04_clockwork_alchemist',
    shortLabel: '04 · Clockwork Alchemist',
    title: 'Clockwork Alchemist (Verdigris Bronze & Teal)',
    palette: 'Oxidized verdigris bronze, teal patina, brass instruments',
  },
  {
    id: 'set_05_ashen_siege',
    shortLabel: '05 · Ashen Siege',
    title: 'Ashen Siege (Cold Forged Steel & Ash)',
    palette: 'Cold forged steel, slate ash, gunmetal, siege wear',
  },
  {
    id: 'set_06_n64_phantasm',
    shortLabel: '06 · N64 Phantasm',
    title: 'N64 Phantasm (Crisp Retro Cobalt & Silver)',
    palette: 'Crisp retro cobalt, silver, bold 4-bit N64/PSX palette',
  },
];

export const DEFAULT_SET_ID = WEAPON_SETS[0].id;

export function getInitialSetId(fallback = DEFAULT_SET_ID) {
  try {
    if (typeof window !== 'undefined' && window.location) {
      const params = new URLSearchParams(window.location.search);
      const q = params.get('set');
      if (q && WEAPON_SETS.some((s) => s.id === q)) return q;
    }
  } catch (_) {}
  return fallback;
}

function readCString(bytes, offset, maxLen) {
  let end = offset;
  const limit = Math.min(bytes.length, offset + maxLen);
  while (end < limit && bytes[end] !== 0) end++;
  let out = '';
  for (let i = offset; i < end; i++) out += String.fromCharCode(bytes[i]);
  return out;
}

/**
 * Parse an uncompressed (type 2) or RLE (type 10) 24-bit/32-bit TGA buffer
 * into top-to-bottom RGBA pixels suitable for DataTexture(flipY = false).
 */
export function parseTGA(arrayBuffer) {
  const bytes = new Uint8Array(arrayBuffer);
  const view = new DataView(arrayBuffer);
  if (bytes.length < 18) throw new Error('TGA buffer too short');

  const idLength = bytes[0];
  const colorMapType = bytes[1];
  const imageType = bytes[2];
  const colorMapLength = view.getUint16(5, true);
  const colorMapEntrySize = bytes[7];
  const width = view.getUint16(12, true);
  const height = view.getUint16(14, true);
  const bpp = bytes[16];
  const descriptor = bytes[17];

  if (imageType !== 2 && imageType !== 10) {
    throw new Error(`Unsupported TGA imageType ${imageType}`);
  }
  if (bpp !== 24 && bpp !== 32) {
    throw new Error(`Unsupported TGA bpp ${bpp}`);
  }
  if (width <= 0 || height <= 0) {
    throw new Error(`Invalid TGA dimensions ${width}x${height}`);
  }

  const bytesPerPixel = bpp >> 3;
  let offset = 18 + idLength;
  if (colorMapType === 1) {
    offset += colorMapLength * Math.ceil(colorMapEntrySize / 8);
  }

  const totalPixels = width * height;
  const raw = new Uint8Array(totalPixels * 4);

  if (imageType === 2) {
    for (let i = 0; i < totalPixels; i++) {
      const b = bytes[offset++];
      const g = bytes[offset++];
      const r = bytes[offset++];
      const a = bytesPerPixel === 4 ? bytes[offset++] : 255;
      const o = i * 4;
      raw[o] = r;
      raw[o + 1] = g;
      raw[o + 2] = b;
      raw[o + 3] = a;
    }
  } else {
    // RLE true-color (type 10)
    let p = 0;
    while (p < totalPixels && offset < bytes.length) {
      const header = bytes[offset++];
      const count = (header & 0x7f) + 1;
      if (header & 0x80) {
        const b = bytes[offset++];
        const g = bytes[offset++];
        const r = bytes[offset++];
        const a = bytesPerPixel === 4 ? bytes[offset++] : 255;
        for (let k = 0; k < count && p < totalPixels; k++, p++) {
          const o = p * 4;
          raw[o] = r;
          raw[o + 1] = g;
          raw[o + 2] = b;
          raw[o + 3] = a;
        }
      } else {
        for (let k = 0; k < count && p < totalPixels; k++, p++) {
          const b = bytes[offset++];
          const g = bytes[offset++];
          const r = bytes[offset++];
          const a = bytesPerPixel === 4 ? bytes[offset++] : 255;
          const o = p * 4;
          raw[o] = r;
          raw[o + 1] = g;
          raw[o + 2] = b;
          raw[o + 3] = a;
        }
      }
    }
  }

  const topOrigin = (descriptor & 0x20) !== 0;
  const rightOrigin = (descriptor & 0x10) !== 0;
  const rgba = new Uint8Array(totalPixels * 4);

  for (let y = 0; y < height; y++) {
    const dstY = topOrigin ? y : (height - 1 - y);
    for (let x = 0; x < width; x++) {
      const dstX = rightOrigin ? (width - 1 - x) : x;
      const srcIdx = (y * width + x) * 4;
      const dstIdx = (dstY * width + dstX) * 4;
      rgba[dstIdx] = raw[srcIdx];
      rgba[dstIdx + 1] = raw[srcIdx + 1];
      rgba[dstIdx + 2] = raw[srcIdx + 2];
      rgba[dstIdx + 3] = raw[srcIdx + 3];
    }
  }

  return { width, height, data: rgba };
}

export function createTGATexture(arrayBuffer) {
  const { width, height, data } = parseTGA(arrayBuffer);
  const tex = new THREE.DataTexture(data, width, height, THREE.RGBAFormat);
  tex.flipY = false;
  tex.wrapS = THREE.RepeatWrapping;
  tex.wrapT = THREE.RepeatWrapping;
  tex.magFilter = THREE.NearestFilter;
  tex.minFilter = THREE.NearestFilter;
  tex.generateMipmaps = false;
  if ('SRGBColorSpace' in THREE) {
    tex.colorSpace = THREE.SRGBColorSpace;
  }
  tex.needsUpdate = true;
  return tex;
}

/**
 * Parse a Quake III MD3 v15 (IDP3) binary file including multi-frame vertex
 * positions/normals and per-frame tags.
 */
export function parseMD3(arrayBuffer) {
  const bytes = new Uint8Array(arrayBuffer);
  const view = new DataView(arrayBuffer);
  if (bytes.length < 108) throw new Error('MD3 buffer too short');

  const magic = readCString(bytes, 0, 4);
  const version = view.getInt32(4, true);
  if (magic !== 'IDP3' || version !== 15) {
    throw new Error(`Invalid MD3 header: magic=${magic} version=${version}`);
  }

  const name = readCString(bytes, 8, 64);
  const numFrames = view.getInt32(76, true);
  const numTags = view.getInt32(80, true);
  const numSurfaces = view.getInt32(84, true);
  const ofsFrames = view.getInt32(92, true);
  const ofsTags = view.getInt32(96, true);
  const ofsSurfaces = view.getInt32(100, true);
  const ofsEof = view.getInt32(104, true);

  if (ofsEof > bytes.length || numFrames < 1 || numSurfaces < 1) {
    throw new Error(`Malformed MD3 header (frames=${numFrames}, surfaces=${numSurfaces}, eof=${ofsEof})`);
  }

  // Parse per-frame tags (numFrames * numTags, 112 bytes each)
  const tagsByName = {};
  const tagNames = [];
  if (numTags > 0 && ofsTags > 0) {
    for (let f = 0; f < numFrames; f++) {
      for (let t = 0; t < numTags; t++) {
        const base = ofsTags + (f * numTags + t) * 112;
        if (base + 112 > bytes.length) break;
        const tagName = readCString(bytes, base, 64);
        const ox = view.getFloat32(base + 64, true) / MD3_UNITS_PER_M;
        const oy = view.getFloat32(base + 68, true) / MD3_UNITS_PER_M;
        const oz = view.getFloat32(base + 72, true) / MD3_UNITS_PER_M;
        const axis = new Float32Array(9);
        for (let k = 0; k < 9; k++) {
          axis[k] = view.getFloat32(base + 76 + k * 4, true);
        }
        if (!tagsByName[tagName]) {
          tagsByName[tagName] = new Array(numFrames);
          tagNames.push(tagName);
        }
        tagsByName[tagName][f] = { origin: [ox, oy, oz], axis };
      }
    }
  }

  // Parse surfaces
  const surfaces = [];
  let surfOff = ofsSurfaces;
  const TWO_PI_255 = (Math.PI * 2) / 255.0;

  for (let s = 0; s < numSurfaces; s++) {
    const sMagic = readCString(bytes, surfOff, 4);
    if (sMagic !== 'IDP3') {
      throw new Error(`Invalid MD3 surface #${s} magic: ${sMagic}`);
    }
    const surfName = readCString(bytes, surfOff + 4, 64);
    const sNumFrames = view.getInt32(surfOff + 72, true);
    const sNumShaders = view.getInt32(surfOff + 76, true);
    const sNumVerts = view.getInt32(surfOff + 80, true);
    const sNumTris = view.getInt32(surfOff + 84, true);
    const ofsTris = view.getInt32(surfOff + 88, true);
    const ofsShaders = view.getInt32(surfOff + 92, true);
    const ofsSt = view.getInt32(surfOff + 96, true);
    const ofsXyzNormal = view.getInt32(surfOff + 100, true);
    const ofsEnd = view.getInt32(surfOff + 104, true);

    const shaders = [];
    for (let sh = 0; sh < sNumShaders; sh++) {
      shaders.push(readCString(bytes, surfOff + ofsShaders + sh * 68, 64));
    }

    const indices = new Uint32Array(sNumTris * 3);
    const triBase = surfOff + ofsTris;
    for (let i = 0; i < sNumTris * 3; i++) {
      indices[i] = view.getInt32(triBase + i * 4, true);
    }

    const uvs = new Float32Array(sNumVerts * 2);
    const stBase = surfOff + ofsSt;
    for (let i = 0; i < sNumVerts * 2; i++) {
      uvs[i] = view.getFloat32(stBase + i * 4, true);
    }

    const framePositions = new Array(sNumFrames);
    const frameNormals = new Array(sNumFrames);
    const xyzBase = surfOff + ofsXyzNormal;

    for (let f = 0; f < sNumFrames; f++) {
      const pos = new Float32Array(sNumVerts * 3);
      const norm = new Float32Array(sNumVerts * 3);
      const fBase = xyzBase + f * sNumVerts * 8;
      for (let v = 0; v < sNumVerts; v++) {
        const vOff = fBase + v * 8;
        pos[v * 3] = view.getInt16(vOff, true) * MD3_XYZ_TO_M;
        pos[v * 3 + 1] = view.getInt16(vOff + 2, true) * MD3_XYZ_TO_M;
        pos[v * 3 + 2] = view.getInt16(vOff + 4, true) * MD3_XYZ_TO_M;

        const zenith = bytes[vOff + 6] * TWO_PI_255;
        const azimuth = bytes[vOff + 7] * TWO_PI_255;
        const sinZ = Math.sin(zenith);
        norm[v * 3] = Math.cos(azimuth) * sinZ;
        norm[v * 3 + 1] = Math.sin(azimuth) * sinZ;
        norm[v * 3 + 2] = Math.cos(zenith);
      }
      framePositions[f] = pos;
      frameNormals[f] = norm;
    }

    surfaces.push({
      name: surfName,
      numFrames: sNumFrames,
      numVerts: sNumVerts,
      numTris: sNumTris,
      shader: shaders[0] || '',
      shaders,
      indices,
      uvs,
      framePositions,
      frameNormals,
    });

    surfOff += ofsEnd;
  }

  return {
    name,
    numFrames,
    numTags,
    numSurfaces,
    ofsFrames,
    tagNames,
    tagsByName,
    surfaces,
  };
}

// ---------------------------------------------------------------------------
// Asset & Set Caching
// ---------------------------------------------------------------------------
const setCache = new Map();
const md3Cache = new Map();
const texCache = new Map();

function resolveSetsBaseUrl(baseUrl) {
  if (baseUrl) return baseUrl.endsWith('/') ? baseUrl : `${baseUrl}/`;
  return new URL('../../cc0_weapon_studies/sets/', import.meta.url).href;
}

async function fetchTexture(url) {
  if (texCache.has(url)) return texCache.get(url);
  const promise = fetch(url)
    .then((r) => {
      if (!r.ok) throw new Error(`HTTP ${r.status} for ${url}`);
      return r.arrayBuffer();
    })
    .then((buf) => createTGATexture(buf))
    .catch((err) => {
      texCache.delete(url);
      throw err;
    });
  texCache.set(url, promise);
  return promise;
}

async function fetchMD3(url) {
  if (md3Cache.has(url)) return md3Cache.get(url);
  const promise = fetch(url)
    .then((r) => {
      if (!r.ok) throw new Error(`HTTP ${r.status} for ${url}`);
      return r.arrayBuffer();
    })
    .then((buf) => parseMD3(buf))
    .catch((err) => {
      md3Cache.delete(url);
      throw err;
    });
  md3Cache.set(url, promise);
  return promise;
}

/**
 * Load a weapon set manifest (set_01_infirmary_relic .. set_06_n64_phantasm)
 * and index its 24 weapons by class and slot_id.
 */
export async function loadWeaponSet(setId = DEFAULT_SET_ID, options = {}) {
  const resolvedId = WEAPON_SETS.some((s) => s.id === setId) ? setId : DEFAULT_SET_ID;
  const setsRoot = resolveSetsBaseUrl(options.setsBaseUrl);
  const setBaseUrl = `${setsRoot}${resolvedId}/`;
  const cacheKey = `${setBaseUrl}`;

  if (setCache.has(cacheKey)) return setCache.get(cacheKey);

  const promise = fetch(`${setBaseUrl}manifest.json`)
    .then((r) => {
      if (!r.ok) throw new Error(`Failed to load manifest for ${resolvedId}: HTTP ${r.status}`);
      return r.json();
    })
    .then((manifest) => {
      const byClass = { sword: [], polearm: [], pistol: [], rifle: [] };
      const bySlot = new Map();
      const weapons = (manifest.weapons || []).map((w) => {
        const cls = String(w.class || 'sword').toLowerCase().replace(/s$/, '');
        const entry = {
          ...w,
          class: cls,
          setId: resolvedId,
          setBaseUrl,
          modelUrl: `${setBaseUrl}${w.model}`,
        };
        if (byClass[cls]) byClass[cls].push(entry);
        bySlot.set(entry.slot_id, entry);
        if (entry.night_study_id) bySlot.set(entry.night_study_id, entry);
        return entry;
      });
      return {
        setId: resolvedId,
        setBaseUrl,
        title: manifest.title || resolvedId,
        description: manifest.description || '',
        manifest,
        weapons,
        byClass,
        bySlot,
      };
    })
    .catch((err) => {
      setCache.delete(cacheKey);
      throw err;
    });

  setCache.set(cacheKey, promise);
  return promise;
}

/**
 * Pick a weapon entry from a loaded set by weapon class and optional slot/index.
 * Defaults polearm to `sunken_abbot` (Proscenium Shear-Halberd) when preferHalberd is set.
 */
export function pickWeaponEntry(weaponSet, weaponClass = 'sword', indexOrSlot = 0) {
  if (!weaponSet) return null;
  if (typeof indexOrSlot === 'string' && weaponSet.bySlot.has(indexOrSlot)) {
    return weaponSet.bySlot.get(indexOrSlot);
  }
  const cls = String(weaponClass).toLowerCase().replace(/s$/, '');
  const list = weaponSet.byClass[cls] || weaponSet.weapons;
  if (!list || list.length === 0) return null;
  const idx = ((Number(indexOrSlot) || 0) % list.length + list.length) % list.length;
  return list[idx];
}

/**
 * Create a live Three.js weapon instance from a weaponEntry returned by loadWeaponSet().
 * Returns an object with:
 *   - root: THREE.Group (orientated so weapon points along -Z, +Y up)
 *   - md3Root: THREE.Group (raw MD3 space inside root)
 *   - entry, md3, surfaces, clips, fps, numFrames, currentFrame
 *   - setFrame(frameFloat), setClipTime(clipName, normT), getTag(name, frameFloat)
 */
export async function createWeaponInstance(weaponEntry, options = {}) {
  const md3 = await fetchMD3(weaponEntry.modelUrl);
  const baseUrl = weaponEntry.setBaseUrl;

  const root = new THREE.Group();
  root.name = `md3_${weaponEntry.slot_id}`;

  const md3Root = new THREE.Group();
  md3Root.quaternion.copy(MD3_TO_THREE_QUAT);
  root.add(md3Root);

  const surfaceInstances = [];

  await Promise.all(
    md3.surfaces.map(async (surf) => {
      let texture = null;
      if (surf.shader) {
        let shaderPath = surf.shader;
        if (!/\.[a-z0-9]+$/i.test(shaderPath)) shaderPath += '.tga';
        const texUrl = `${baseUrl}${shaderPath}`;
        try {
          texture = await fetchTexture(texUrl);
        } catch (_) {
          texture = null;
        }
      }

      const geo = new THREE.BufferGeometry();
      const posArr = new Float32Array(surf.framePositions[0]);
      const normArr = new Float32Array(surf.frameNormals[0]);
      const posAttr = new THREE.BufferAttribute(posArr, 3);
      const normAttr = new THREE.BufferAttribute(normArr, 3);
      posAttr.setUsage(surf.numFrames > 1 ? THREE.DynamicDrawUsage : THREE.StaticDrawUsage);
      normAttr.setUsage(surf.numFrames > 1 ? THREE.DynamicDrawUsage : THREE.StaticDrawUsage);

      geo.setAttribute('position', posAttr);
      geo.setAttribute('normal', normAttr);
      geo.setAttribute('uv', new THREE.BufferAttribute(new Float32Array(surf.uvs), 2));
      geo.setIndex(new THREE.BufferAttribute(new Uint32Array(surf.indices), 1));
      geo.computeBoundingSphere();

      const mat = new THREE.MeshStandardMaterial({
        map: texture,
        color: texture ? 0xffffff : 0xc9a66b,
        roughness: options.roughness ?? 0.58,
        metalness: options.metalness ?? 0.25,
        side: THREE.DoubleSide,
      });

      const mesh = new THREE.Mesh(geo, mat);
      mesh.name = surf.name || 'surface';
      md3Root.add(mesh);

      surfaceInstances.push({
        surf,
        mesh,
        geo,
        posAttr,
        normAttr,
        posArr,
        normArr,
      });
    })
  );

  // Align grip tag to origin if tag_grip is present
  const gripFrames = md3.tagsByName.tag_grip;
  if (gripFrames && gripFrames[0]) {
    const [gx, gy, gz] = gripFrames[0].origin;
    md3Root.position.set(gy, -gz, gx); // -MD3_TO_THREE * grip
  }

  const inst = {
    root,
    md3Root,
    entry: weaponEntry,
    md3,
    surfaces: surfaceInstances,
    clips: weaponEntry.clips || null,
    fps: weaponEntry.fps || 30,
    numFrames: md3.numFrames,
    currentFrame: 0,
    setFrame(frameFloat) {
      return setWeaponFrame(inst, frameFloat);
    },
    setClipTime(clipName, normT) {
      return setClipTime(inst, clipName, normT);
    },
    getTag(tagName, frameFloat = inst.currentFrame) {
      return sampleMD3Tag(inst, tagName, frameFloat);
    },
    dispose() {
      for (const s of surfaceInstances) {
        s.geo.dispose();
        s.mesh.material.dispose();
      }
    },
  };

  return inst;
}

/**
 * Smoothly interpolate all surface vertices and normals to a fractional MD3 frame.
 */
export function setWeaponFrame(inst, frameFloat) {
  if (!inst || !inst.surfaces) return;
  const maxF = Math.max(0, inst.numFrames - 1);
  const clamped = Math.max(0, Math.min(maxF, Number(frameFloat) || 0));
  if (Math.abs(clamped - inst.currentFrame) < 1e-4) return;
  inst.currentFrame = clamped;

  if (maxF === 0) return;

  const f0 = Math.floor(clamped);
  const f1 = Math.min(maxF, f0 + 1);
  const alpha = clamped - f0;

  for (const s of inst.surfaces) {
    const sfMax = Math.max(0, s.surf.numFrames - 1);
    const a = Math.min(f0, sfMax);
    const b = Math.min(f1, sfMax);
    const p0 = s.surf.framePositions[a];
    const p1 = s.surf.framePositions[b];
    const n0 = s.surf.frameNormals[a];
    const n1 = s.surf.frameNormals[b];
    const dstP = s.posArr;
    const dstN = s.normArr;

    if (a === b || alpha <= 1e-5) {
      dstP.set(p0);
      dstN.set(n0);
    } else if (alpha >= 1 - 1e-5) {
      dstP.set(p1);
      dstN.set(n1);
    } else {
      const inv = 1.0 - alpha;
      for (let i = 0; i < dstP.length; i++) {
        dstP[i] = p0[i] * inv + p1[i] * alpha;
        dstN[i] = n0[i] * inv + n1[i] * alpha;
      }
    }
    s.posAttr.needsUpdate = true;
    s.normAttr.needsUpdate = true;
  }
}

/**
 * Drive a named clip ('breech_open', 'rearm', 'fire', or 'rest') at normalized time [0..1].
 * Gracefully no-ops on 1-frame MD3s or weapons without the named clip.
 */
export function setClipTime(inst, clipName, normT = 0) {
  if (!inst) return false;
  if (!clipName || clipName === 'rest' || inst.numFrames <= 1) {
    setWeaponFrame(inst, 0);
    return false;
  }
  const clips = inst.clips || inst.entry?.clips;
  const clip = clips && clips[clipName];
  if (!clip || typeof clip.start !== 'number' || typeof clip.count !== 'number' || clip.count < 1) {
    setWeaponFrame(inst, 0);
    return false;
  }
  const t = Math.max(0, Math.min(1, Number(normT) || 0));
  const frame = clip.start + t * Math.max(0, clip.count - 1);
  setWeaponFrame(inst, frame);
  return true;
}

/**
 * Sample an MD3 tag's origin in Three.js root-local space (metres).
 */
export function sampleMD3Tag(inst, tagName, frameFloat = 0) {
  const frames = inst?.md3?.tagsByName?.[tagName];
  if (!frames || frames.length === 0) return null;
  const maxF = frames.length - 1;
  const clamped = Math.max(0, Math.min(maxF, Number(frameFloat) || 0));
  const f0 = Math.floor(clamped);
  const f1 = Math.min(maxF, f0 + 1);
  const a = clamped - f0;
  const o0 = frames[f0].origin;
  const o1 = frames[f1].origin;
  const v = new THREE.Vector3(
    o0[0] + (o1[0] - o0[0]) * a,
    o0[1] + (o1[1] - o0[1]) * a,
    o0[2] + (o1[2] - o0[2]) * a
  );
  v.applyQuaternion(MD3_TO_THREE_QUAT).add(inst.md3Root.position);
  return v;
}

/**
 * High-level weapon rig controller for a rhythm prototype:
 * Manages active weapon set (01..06), active weapon class (sword/polearm/pistol/rifle),
 * variant index (0..5), automatic Proscenium Shear-Halberd selection for polearm,
 * graceful placeholder fallback, and cylinder/lever/fire clip animation playback.
 */
export class RhythmWeaponRig {
  constructor(mountGroup, options = {}) {
    this.mountGroup = mountGroup;
    this.fallbackObject = options.fallbackObject || null;
    this.scale = options.scale ?? 1.0;
    this.onChange = options.onChange || null;

    this.setId = getInitialSetId(options.initialSetId || DEFAULT_SET_ID);
    this.weaponClass = options.initialClass || 'sword';
    this.variantByClass = {
      sword: 0,
      polearm: 'sunken_abbot', // Proscenium Shear-Halberd
      pistol: 0,
      rifle: 0,
    };

    this.weaponSet = null;
    this.instance = null;
    this.loadSeq = 0;

    // Animation state
    this.fireAnim = 0;       // 0..1 countdown
    this.rearmAnim = 0;      // 0..1 countdown
    this.breechOpen = 0;     // 0..1 smooth cylinder swing-out
    this.rearmPhase = 0;     // continuous chamber-index phase during reload
  }

  async setWeaponSet(setId) {
    this.setId = WEAPON_SETS.some((s) => s.id === setId) ? setId : DEFAULT_SET_ID;
    return this.refresh();
  }

  async setWeaponClass(weaponClass, variant = undefined) {
    const cls = String(weaponClass).toLowerCase().replace(/s$/, '');
    if (!['sword', 'polearm', 'pistol', 'rifle'].includes(cls)) return;
    this.weaponClass = cls;
    if (variant !== undefined) this.variantByClass[cls] = variant;
    return this.refresh();
  }

  async cycleVariant(delta = 1) {
    if (!this.weaponSet) return;
    const list = this.weaponSet.byClass[this.weaponClass] || [];
    if (list.length === 0) return;
    const cur = this.variantByClass[this.weaponClass];
    let idx = typeof cur === 'string'
      ? Math.max(0, list.findIndex((w) => w.slot_id === cur || w.night_study_id === cur))
      : (Number(cur) || 0);
    idx = (idx + delta + list.length) % list.length;
    this.variantByClass[this.weaponClass] = idx;
    return this.refresh();
  }

  triggerFire() {
    this.fireAnim = 1.0;
  }

  triggerRearm() {
    this.rearmAnim = 1.0;
  }

  async refresh() {
    const seq = ++this.loadSeq;
    try {
      const set = await loadWeaponSet(this.setId);
      if (seq !== this.loadSeq) return null;
      this.weaponSet = set;

      const entry = pickWeaponEntry(set, this.weaponClass, this.variantByClass[this.weaponClass]);
      if (!entry) throw new Error(`No weapon entry for class=${this.weaponClass}`);

      const inst = await createWeaponInstance(entry);
      if (seq !== this.loadSeq) {
        inst.dispose();
        return null;
      }

      if (this.instance) {
        this.mountGroup.remove(this.instance.root);
        this.instance.dispose();
      }

      inst.root.scale.setScalar(this.scale);
      this.mountGroup.add(inst.root);
      this.instance = inst;

      if (this.fallbackObject) this.fallbackObject.visible = false;
      if (this.onChange) this.onChange(entry, set);
      return inst;
    } catch (err) {
      if (seq === this.loadSeq && this.fallbackObject) {
        this.fallbackObject.visible = true;
      }
      return null;
    }
  }

  /**
   * Advance multi-frame MD3 weapon clips:
   * - Pistols: `breech_open` cylinder swing-out while reloading / bullet-time,
   *   `rearm` chamber index pulse, `fire` hammer/recoil on shot.
   * - Rifles: `rearm` lever-action throw during reload or cycling, `fire` bolt/recoil on shot.
   * - Swords/Polearms: cleanly rests at frame 0.
   */
  update(dt, { reloading = false, bulletTime = false } = {}) {
    if (!this.instance) return;
    const step = Math.min(0.1, Math.max(0, dt || 0));

    if (this.fireAnim > 0) this.fireAnim = Math.max(0, this.fireAnim - step * 4.5);
    if (this.rearmAnim > 0) this.rearmAnim = Math.max(0, this.rearmAnim - step * 1.65);

    const targetBreech = reloading ? 1.0 : (bulletTime ? 0.65 : 0.0);
    this.breechOpen += (targetBreech - this.breechOpen) * Math.min(1, step * 10.0);

    const cls = this.instance.entry.class;
    const clips = this.instance.clips;

    if (cls === 'pistol' && clips) {
      if (reloading && clips.breech_open) {
        // Hold cylinder swung out; pulse rearm chamber index midway through reload
        if (this.rearmAnim > 0.05 && clips.rearm) {
          setClipTime(this.instance, 'rearm', 1.0 - this.rearmAnim);
        } else {
          setClipTime(this.instance, 'breech_open', this.breechOpen);
        }
      } else if (this.fireAnim > 0.01 && clips.fire) {
        setClipTime(this.instance, 'fire', 1.0 - this.fireAnim);
      } else if (this.breechOpen > 0.02 && clips.breech_open) {
        setClipTime(this.instance, 'breech_open', this.breechOpen);
      } else {
        setWeaponFrame(this.instance, 0);
      }
    } else if (cls === 'rifle' && clips) {
      if (reloading && clips.rearm) {
        this.rearmPhase = (this.rearmPhase + step * 1.15) % 1.0;
        setClipTime(this.instance, 'rearm', this.rearmPhase);
      } else if (this.rearmAnim > 0.01 && clips.rearm) {
        setClipTime(this.instance, 'rearm', 1.0 - this.rearmAnim);
      } else if (this.fireAnim > 0.01 && clips.fire) {
        setClipTime(this.instance, 'fire', 1.0 - this.fireAnim);
      } else {
        this.rearmPhase = 0;
        setWeaponFrame(this.instance, 0);
      }
    } else {
      setWeaponFrame(this.instance, 0);
    }
  }
}

/**
 * Populate a <select> element with the 6 CC0 MD3 weapon sets.
 */
export function populateSetSelect(selectEl, initialSetId = getInitialSetId()) {
  if (!selectEl) return;
  selectEl.innerHTML = '';
  for (const s of WEAPON_SETS) {
    const opt = document.createElement('option');
    opt.value = s.id;
    opt.textContent = `Set: ${s.shortLabel}`;
    opt.title = s.title;
    if (s.id === initialSetId) opt.selected = true;
    selectEl.appendChild(opt);
  }
}
