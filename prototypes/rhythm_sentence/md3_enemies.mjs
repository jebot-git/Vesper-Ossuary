/**
 * Sega Saturn / PSX Angular MD3 v15 (IDP3) + RGB555 Bayer TGA Enemy Loader
 * for the Vesper Ossuary Clear Rhythmic Sentence VR Combat Prototype.
 *
 * - Zero CDN dependencies (uses vendored Three.js module).
 * - Parses MD3 v15 binary including 36-frame vertex/normal animation
 *   (rest f0, idle f1..12, tell_strike f13..24, stagger f25..35)
 *   and per-frame tags (tag_origin, tag_head, tag_weakpoint, tag_weapon).
 * - Decodes 24-bit and 32-bit uncompressed/RLE TGA skins into crisp
 *   nearest-neighbor THREE.DataTexture.
 * - Supports selective world greyscale via a shared uDesaturate uniform
 *   injected into MeshStandardMaterial.onBeforeCompile.
 */

import * as THREE from '../../tools/three_rhythm/node_modules/three/build/three.module.js';

export const MD3_UNITS_PER_M = 32.0;
const MD3_XYZ_TO_M = 1.0 / (64.0 * MD3_UNITS_PER_M); // 1 / 2048

// Orthonormal rotation: MD3 (+X fwd, +Y left, +Z up) -> Three.js (+Z fwd, +X left, +Y up)
// This aligns +Z forward so Three.js Object3D.lookAt(playerPos) faces the enemy directly at the player.
export const MD3_ENEMY_TO_THREE_QUAT = new THREE.Quaternion().setFromRotationMatrix(
  new THREE.Matrix4().set(
    0, 1, 0, 0,
    0, 0, 1, 0,
    1, 0, 0, 0,
    0, 0, 0, 1
  )
);

export const DEFAULT_ENCOUNTER_IDS = ['ward_husk', 'scythe_warden', 'theatre_butcher'];

export const DEFAULT_CLIPS = {
  rest: { start: 0, count: 1 },
  idle: { start: 1, count: 12 },
  tell_strike: { start: 13, count: 12 },
  stagger: { start: 25, count: 11 },
};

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
    throw new Error(
      `Malformed MD3 header (frames=${numFrames}, surfaces=${numSurfaces}, eof=${ofsEof})`
    );
  }

  // Parse per-frame tags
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

/**
 * Inject a shared uDesaturate uniform into any Three.js built-in material
 * so world/arena/enemy materials turn monochrome greyscale during reload &
 * spellcasting bullet-time while player hands, weapons, and runes stay full color.
 */
export function attachDesaturateHook(material, desaturateUniform) {
  if (!material || !desaturateUniform) return material;
  const prevOnBeforeCompile = material.onBeforeCompile;
  material.onBeforeCompile = (shader, renderer) => {
    if (prevOnBeforeCompile) prevOnBeforeCompile(shader, renderer);
    shader.uniforms.uDesaturate = desaturateUniform;
    shader.fragmentShader =
      'uniform float uDesaturate;\n' +
      shader.fragmentShader.replace(
        '#include <dithering_fragment>',
        `#include <dithering_fragment>
        float _vesperLuma = dot(gl_FragColor.rgb, vec3(0.299, 0.587, 0.114));
        gl_FragColor.rgb = mix(gl_FragColor.rgb, vec3(_vesperLuma * 0.90), clamp(uDesaturate, 0.0, 1.0));`
      );
  };
  material.customProgramCacheKey = () => 'vesper_desat_v1';
  material.needsUpdate = true;
  return material;
}

// ---------------------------------------------------------------------------
// Roster & Asset Caches
// ---------------------------------------------------------------------------
const rosterCache = new Map();
const md3Cache = new Map();
const texCache = new Map();

function resolveRosterBaseUrl(baseUrl) {
  if (baseUrl) return baseUrl.endsWith('/') ? baseUrl : `${baseUrl}/`;
  return new URL('../cc0_enemy_roster_psx/', import.meta.url).href;
}

async function fetchMD3(url) {
  if (md3Cache.has(url)) return md3Cache.get(url);
  const p = fetch(url)
    .then((r) => {
      if (!r.ok) throw new Error(`HTTP ${r.status} for ${url}`);
      return r.arrayBuffer();
    })
    .then((buf) => parseMD3(buf))
    .catch((err) => {
      md3Cache.delete(url);
      throw err;
    });
  md3Cache.set(url, p);
  return p;
}

async function fetchTGATexture(url) {
  if (texCache.has(url)) return texCache.get(url);
  const p = fetch(url)
    .then((r) => {
      if (!r.ok) throw new Error(`HTTP ${r.status} for ${url}`);
      return r.arrayBuffer();
    })
    .then((buf) => createTGATexture(buf))
    .catch((err) => {
      texCache.delete(url);
      throw err;
    });
  texCache.set(url, p);
  return p;
}

/**
 * Load the PSX enemy roster manifest from prototypes/cc0_enemy_roster_psx/manifest.json.
 */
export async function loadEnemyRoster(options = {}) {
  const baseUrl = resolveRosterBaseUrl(options.baseUrl);
  if (rosterCache.has(baseUrl)) return rosterCache.get(baseUrl);

  const p = fetch(`${baseUrl}manifest.json`)
    .then((r) => {
      if (!r.ok) throw new Error(`Failed to load enemy roster manifest: HTTP ${r.status}`);
      return r.json();
    })
    .then((manifest) => {
      const byId = new Map();
      const enemies = (manifest.enemies || []).map((e) => {
        const entry = {
          ...e,
          baseUrl,
          modelUrl: `${baseUrl}${e.model}`,
          skinUrl: e.skin ? `${baseUrl}${e.skin}` : null,
          clips: e.clips || manifest.clips || DEFAULT_CLIPS,
          fps: e.fps || manifest.fps || 15,
        };
        byId.set(entry.id, entry);
        return entry;
      });
      return { baseUrl, manifest, enemies, byId };
    })
    .catch((err) => {
      rosterCache.delete(baseUrl);
      throw err;
    });

  rosterCache.set(baseUrl, p);
  return p;
}

/**
 * Create a live animated Three.js enemy instance from a roster entry.
 */
export async function createEnemyInstance(entry, options = {}) {
  const md3 = await fetchMD3(entry.modelUrl);
  const baseUrl = entry.baseUrl || resolveRosterBaseUrl(options.baseUrl);
  const desaturateUniform = options.desaturateUniform || null;

  const root = new THREE.Group();
  root.name = `psx_enemy_${entry.id}`;

  const md3Root = new THREE.Group();
  md3Root.quaternion.copy(MD3_ENEMY_TO_THREE_QUAT);
  root.add(md3Root);

  const surfaceInstances = [];

  await Promise.all(
    md3.surfaces.map(async (surf) => {
      let texture = null;
      const skinCandidates = [];
      if (entry.skinUrl) skinCandidates.push(entry.skinUrl);
      if (surf.shader) {
        let p = surf.shader;
        if (!/\.[a-z0-9]+$/i.test(p)) p += '.tga';
        skinCandidates.push(`${baseUrl}${p}`);
      }
      for (const texUrl of skinCandidates) {
        try {
          texture = await fetchTGATexture(texUrl);
          break;
        } catch (_) {
          texture = null;
        }
      }

      const geo = new THREE.BufferGeometry();
      const posArr = new Float32Array(surf.framePositions[0]);
      const normArr = new Float32Array(surf.frameNormals[0]);
      const posAttr = new THREE.BufferAttribute(posArr, 3);
      const normAttr = new THREE.BufferAttribute(normArr, 3);
      posAttr.setUsage(THREE.DynamicDrawUsage);
      normAttr.setUsage(THREE.DynamicDrawUsage);

      geo.setAttribute('position', posAttr);
      geo.setAttribute('normal', normAttr);
      geo.setAttribute('uv', new THREE.BufferAttribute(new Float32Array(surf.uvs), 2));
      geo.setIndex(new THREE.BufferAttribute(new Uint32Array(surf.indices), 1));
      geo.computeBoundingSphere();

      const mat = new THREE.MeshStandardMaterial({
        map: texture,
        color: texture ? 0xffffff : 0xb89f8c,
        roughness: options.roughness ?? 0.80,
        metalness: options.metalness ?? 0.08,
        flatShading: true,
        side: THREE.DoubleSide,
      });

      if (desaturateUniform) {
        attachDesaturateHook(mat, desaturateUniform);
      }

      const mesh = new THREE.Mesh(geo, mat);
      mesh.name = surf.name || entry.id;
      mesh.castShadow = false;
      mesh.receiveShadow = true;
      md3Root.add(mesh);

      surfaceInstances.push({
        surf,
        mesh,
        mat,
        geo,
        posAttr,
        normAttr,
        posArr,
        normArr,
      });
    })
  );

  const inst = {
    id: entry.id,
    name: entry.name || entry.id,
    entry,
    md3,
    root,
    md3Root,
    surfaces: surfaceInstances,
    clips: entry.clips || DEFAULT_CLIPS,
    fps: entry.fps || 15,
    attackPeakFrame: entry.attack_peak_frame ?? 20,
    numFrames: md3.numFrames,
    currentFrame: -1,

    setFrame(frameFloat) {
      setEnemyFrame(inst, frameFloat);
    },

    setClipTime(clipName, normT) {
      return setEnemyClipTime(inst, clipName, normT);
    },

    setEmissive(hexColor, intensity = 0) {
      for (const s of surfaceInstances) {
        s.mat.emissive.setHex(hexColor);
        s.mat.emissiveIntensity = intensity;
      }
    },

    getTagLocal(tagName, frameFloat = inst.currentFrame) {
      return sampleEnemyTag(inst, tagName, frameFloat);
    },

    getTagWorld(tagName, outVec = new THREE.Vector3(), frameFloat = inst.currentFrame) {
      const local = sampleEnemyTag(inst, tagName, frameFloat);
      if (!local) {
        outVec.set(0, (entry.target_height_m || 1.8) * 0.65, 0);
      } else {
        outVec.copy(local);
      }
      root.updateMatrixWorld(false);
      return outVec.applyMatrix4(root.matrixWorld);
    },

    dispose() {
      for (const s of surfaceInstances) {
        s.geo.dispose();
        s.mat.dispose();
      }
    },
  };

  setEnemyFrame(inst, 1);
  return inst;
}

/**
 * Smoothly interpolate all surface vertices and normals to a fractional MD3 frame.
 */
export function setEnemyFrame(inst, frameFloat) {
  if (!inst || !inst.surfaces) return;
  const maxF = Math.max(0, inst.numFrames - 1);
  const clamped = Math.max(0, Math.min(maxF, Number(frameFloat) || 0));
  if (Math.abs(clamped - inst.currentFrame) < 1e-4) return;
  inst.currentFrame = clamped;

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
 * Drive a named enemy clip ('rest', 'idle', 'tell_strike', 'stagger') at normalized time [0..1].
 */
export function setEnemyClipTime(inst, clipName, normT = 0) {
  if (!inst) return false;
  const clip = (inst.clips && inst.clips[clipName]) || DEFAULT_CLIPS[clipName];
  if (!clip || clip.count < 1) {
    setEnemyFrame(inst, 0);
    return false;
  }
  const t = Math.max(0, Math.min(1, Number(normT) || 0));
  const frame = clip.start + t * Math.max(0, clip.count - 1);
  setEnemyFrame(inst, frame);
  return true;
}

/**
 * Sample an MD3 tag's origin in Three.js root-local space (metres).
 */
export function sampleEnemyTag(inst, tagName, frameFloat = 0) {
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
  v.applyQuaternion(MD3_ENEMY_TO_THREE_QUAT);
  return v;
}
