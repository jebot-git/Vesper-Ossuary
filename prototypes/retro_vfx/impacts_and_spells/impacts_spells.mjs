/**
 * Saturn / Dreamcast / PSX Animated Combat Impacts, Spell Runes & Horror Special FX
 *
 * Exports:
 *   - IMPACT_KINDS
 *   - spawnImpact(kind, pos, axis, options)
 *   - updateImpacts(dt)
 *   - clearImpacts()
 *
 * Preserves all native/combat_fx.hpp Accents (Edge, Point, Blunt, Parry, Counter, Cast)
 * and effects/combat.json events with THREE.NearestFilter 64x64x6 pixel-art flipbooks
 * and strictly angular faceted 3D shard geometry.
 */
import * as THREE from "../../../tools/three_rhythm/node_modules/three/build/three.module.js";

export const IMPACT_KINDS = [
  "impact_edge",
  "impact_point_weakpoint",
  "impact_blunt_stagger",
  "impact_parry_catch",
  "impact_counter",
  "impact_cast_rune",
  "fx_tackle_shockwave",
  "fx_rupture_spray",
  "fx_lantern_cone",
  "fx_mimic_snap",
  "fx_doppelganger_shatter",
];

const EVENT_ALIAS = {
  player_edge: "impact_edge",
  melee_arc: "impact_edge",
  edge: "impact_edge",
  player_point: "impact_point_weakpoint",
  player_shot: "impact_point_weakpoint",
  weakpoint_hit: "impact_point_weakpoint",
  point: "impact_point_weakpoint",
  player_blunt: "impact_blunt_stagger",
  stagger_break: "impact_blunt_stagger",
  blunt: "impact_blunt_stagger",
  player_parry: "impact_parry_catch",
  intercept_spark: "impact_parry_catch",
  player_catch: "impact_parry_catch",
  parry: "impact_parry_catch",
  player_counter: "impact_counter",
  counter_open: "impact_counter",
  counter: "impact_counter",
  player_cast: "impact_cast_rune",
  player_loose: "impact_cast_rune",
  player_focus: "impact_cast_rune",
  cast: "impact_cast_rune",
  tackle_dust: "fx_tackle_shockwave",
  tackle_shockwave: "fx_tackle_shockwave",
  rupture_spray: "fx_rupture_spray",
  lantern_cone: "fx_lantern_cone",
  mimic_snap: "fx_mimic_snap",
  doppelganger_shatter: "fx_doppelganger_shatter",
};

const FLIPBOOK_SPECS = {
  hit_sparks:   { file: "./textures/flipbook_hit_sparks.png",   frames: 6, fps: 18, additive: true },
  ichor_splash: { file: "./textures/flipbook_ichor_splash.png", frames: 6, fps: 16, additive: false },
  dither_smoke: { file: "./textures/flipbook_dither_smoke.png", frames: 6, fps: 12, additive: false },
  rune_sigil:   { file: "./textures/flipbook_rune_sigil.png",   frames: 6, fps: 12, additive: true },
};

const KIND_CONFIG = {
  impact_edge:             { color: 0xffb94a, accent: 0xfff0c8, flipbook: "hit_sparks",   duration: 0.30, shards: 6, speed: 1.6, gravity: 0.4, scale: 0.55 },
  impact_point_weakpoint:  { color: 0xffd27a, accent: 0xffffff, flipbook: "hit_sparks",   duration: 0.34, shards: 8, speed: 2.1, gravity: 0.2, scale: 0.62 },
  impact_blunt_stagger:    { color: 0xd8a052, accent: 0x8f8a80, flipbook: "dither_smoke", duration: 0.42, shards: 8, speed: 1.4, gravity: 2.2, scale: 0.72 },
  impact_parry_catch:      { color: 0xb8ebe0, accent: 0xffffff, flipbook: "hit_sparks",   duration: 0.28, shards: 8, speed: 1.9, gravity: 0.1, scale: 0.58 },
  impact_counter:          { color: 0xffc65c, accent: 0xfff4d6, flipbook: "hit_sparks",   duration: 0.44, shards: 6, speed: 1.8, gravity: 0.2, scale: 0.66 },
  impact_cast_rune:        { color: 0x8ae0d4, accent: 0xf0b858, flipbook: "rune_sigil",   duration: 0.72, shards: 4, speed: 0.5, gravity: 0.0, scale: 0.78 },
  fx_tackle_shockwave:     { color: 0x9c9484, accent: 0x6e6a62, flipbook: "dither_smoke", duration: 0.48, shards: 10, speed: 1.8, gravity: 2.6, scale: 0.92 },
  fx_rupture_spray:        { color: 0x9c1e24, accent: 0xd8ccb0, flipbook: "ichor_splash", duration: 0.50, shards: 10, speed: 1.9, gravity: 3.4, scale: 0.68 },
  fx_lantern_cone:         { color: 0xffb44c, accent: 0xfff0c0, flipbook: "hit_sparks",   duration: 2.40, shards: 8, speed: 0.25, gravity: -0.15, scale: 1.00 },
  fx_mimic_snap:           { color: 0xe84828, accent: 0xe6d6b4, flipbook: "hit_sparks",   duration: 0.45, shards: 10, speed: 2.0, gravity: 1.2, scale: 0.78 },
  fx_doppelganger_shatter: { color: 0x262c38, accent: 0xc8e4ec, flipbook: "hit_sparks",   duration: 0.62, shards: 14, speed: 2.2, gravity: 2.8, scale: 0.80 },
};

const _texLoader = new THREE.TextureLoader();
const _baseTextures = new Map();
const _active = [];

function _getFlipbookTexture(key) {
  const spec = FLIPBOOK_SPECS[key];
  let base = _baseTextures.get(key);
  if (!base) {
    const url = new URL(spec.file, import.meta.url).href;
    base = _texLoader.load(url);
    base.magFilter = THREE.NearestFilter;
    base.minFilter = THREE.NearestFilter;
    base.generateMipmaps = false;
    base.colorSpace = THREE.SRGBColorSpace;
    base.wrapS = THREE.ClampToEdgeWrapping;
    base.wrapT = THREE.ClampToEdgeWrapping;
    _baseTextures.set(key, base);
  }
  const tex = base.clone();
  tex.needsUpdate = true;
  tex.repeat.set(1 / spec.frames, 1);
  tex.offset.set(0, 0);
  tex.magFilter = THREE.NearestFilter;
  tex.minFilter = THREE.NearestFilter;
  tex.generateMipmaps = false;
  return tex;
}

function _toVec3(v, fallback) {
  if (!v) return fallback.clone();
  if (v.isVector3) return v.clone();
  if (Array.isArray(v)) return new THREE.Vector3(v[0] || 0, v[1] || 0, v[2] || 0);
  return new THREE.Vector3(v.x || 0, v.y || 0, v.z || 0);
}

/**
 * Spawn an animated Saturn/PSX/DC impact, rune, or horror special effect.
 * @param {string} kind - Canonical FX id or native/combat_fx.hpp / combat.json event name.
 * @param {THREE.Vector3|number[]|object} pos - World position in metres.
 * @param {THREE.Vector3|number[]|object} [axis] - Primary direction / normal vector.
 * @param {object} [options] - { parent, scene, scale, duration, mode }
 */
export function spawnImpact(kind, pos = [0, 1.2, 0], axis = [0, 0, 1], options = {}) {
  const key = KIND_CONFIG[kind] ? kind : (EVENT_ALIAS[String(kind || "").toLowerCase()] || "impact_edge");
  const cfg = KIND_CONFIG[key];
  const spec = FLIPBOOK_SPECS[cfg.flipbook];

  const group = new THREE.Group();
  group.name = `retro_vfx_${key}`;
  group.position.copy(_toVec3(pos, new THREE.Vector3(0, 1.2, 0)));

  const dir = _toVec3(axis, new THREE.Vector3(0, 0, 1));
  if (dir.lengthSq() > 1e-6) {
    dir.normalize();
    group.quaternion.setFromUnitVectors(new THREE.Vector3(0, 0, 1), dir);
  }

  const scale = (options.scale ?? 1.0) * cfg.scale;
  const duration = options.duration ?? cfg.duration;

  // 1. Crisp 64x64x6 NEAREST pixel-art flipbook billboard sprite
  const tex = _getFlipbookTexture(cfg.flipbook);
  const spriteMat = new THREE.SpriteMaterial({
    map: tex,
    color: 0xffffff,
    transparent: true,
    depthWrite: false,
    blending: spec.additive ? THREE.AdditiveBlending : THREE.NormalBlending,
    alphaTest: spec.additive ? 0.01 : 0.35,
  });
  const sprite = new THREE.Sprite(spriteMat);
  sprite.scale.set(scale, scale, 1);
  group.add(sprite);

  // 2. Strictly angular faceted 3D shard / cone / rune geometry (zero spheres!)
  const shards = [];
  const shardGeo = key === "fx_lantern_cone"
    ? new THREE.ConeGeometry(0.42 * scale, 1.35 * scale, 8, 1, true)
    : (key === "fx_doppelganger_shatter"
      ? new THREE.OctahedronGeometry(0.08 * scale, 0)
      : new THREE.ConeGeometry(0.035 * scale, 0.22 * scale, 4, 1));

  if (key === "fx_lantern_cone") {
    const beamMat = new THREE.MeshBasicMaterial({
      color: cfg.color,
      transparent: true,
      opacity: 0.28,
      side: THREE.DoubleSide,
      depthWrite: false,
      blending: THREE.AdditiveBlending,
    });
    const beam = new THREE.Mesh(shardGeo, beamMat);
    beam.rotation.x = Math.PI * 0.5;
    beam.position.z = 0.68 * scale;
    group.add(beam);
    shards.push({ mesh: beam, vel: new THREE.Vector3(), spin: new THREE.Vector3(0, 0, 0.35), isBeam: true });
  } else {
    for (let i = 0; i < cfg.shards; i++) {
      const a = (Math.PI * 2 * i) / cfg.shards + (i % 2) * 0.22;
      const mat = new THREE.MeshBasicMaterial({
        color: i % 2 === 0 ? cfg.color : cfg.accent,
        transparent: true,
        opacity: 0.95,
        blending: spec.additive ? THREE.AdditiveBlending : THREE.NormalBlending,
        depthWrite: !spec.additive,
      });
      const mesh = new THREE.Mesh(shardGeo, mat);
      const radial = new THREE.Vector3(Math.cos(a), Math.sin(a), key === "fx_tackle_shockwave" ? 0.05 : ((i % 3) - 1) * 0.45).normalize();
      if (key === "fx_tackle_shockwave") {
        radial.set(Math.cos(a), 0.25, Math.sin(a)).normalize();
      }
      mesh.position.copy(radial).multiplyScalar(0.06 * scale);
      mesh.quaternion.setFromUnitVectors(new THREE.Vector3(0, 1, 0), radial);
      if (key === "fx_doppelganger_shatter") {
        mesh.scale.set(1.4, 0.25, 1.8);
      }
      group.add(mesh);
      shards.push({
        mesh,
        vel: radial.multiplyScalar(cfg.speed * (0.7 + 0.6 * ((i * 7) % 5) / 4)),
        spin: new THREE.Vector3((i % 3) - 1, ((i + 1) % 3) - 1, ((i + 2) % 3) - 1).multiplyScalar(4.5),
        isBeam: false,
      });
    }
  }

  const host = options.parent || options.scene;
  if (host) host.add(group);

  const handle = {
    kind: key,
    group,
    sprite,
    tex,
    spec,
    cfg,
    shards,
    sharedGeo: shardGeo,
    age: 0,
    duration,
    alive: true,
  };
  _active.push(handle);
  return handle;
}

/**
 * Advance all active impacts/spells by dt seconds.
 * @param {number} dt
 */
export function updateImpacts(dt) {
  const step = Math.min(Math.max(dt || 0, 0), 0.1);
  for (let i = _active.length - 1; i >= 0; i--) {
    const fx = _active[i];
    fx.age += step;
    const u = Math.min(1, fx.age / Math.max(fx.duration, 1e-4));

    // Step pixel-art flipbook frame cleanly (NEAREST discrete frames)
    const frame = Math.min(fx.spec.frames - 1, Math.floor(fx.age * fx.spec.fps) % fx.spec.frames);
    fx.tex.offset.x = frame / fx.spec.frames;
    fx.sprite.material.opacity = fx.kind === "fx_lantern_cone"
      ? 0.65 + 0.25 * Math.sin(fx.age * 9.0)
      : Math.max(0, 1.0 - u * u);

    // Animate angular shards
    for (const s of fx.shards) {
      if (s.isBeam) {
        s.mesh.rotation.z += s.spin.z * step;
        s.mesh.material.opacity = 0.24 + 0.08 * Math.sin(fx.age * 7.0);
        continue;
      }
      s.vel.y -= fx.cfg.gravity * step;
      s.mesh.position.addScaledVector(s.vel, step);
      s.mesh.rotation.x += s.spin.x * step;
      s.mesh.rotation.y += s.spin.y * step;
      s.mesh.material.opacity = Math.max(0, 1.0 - u);
      const shrink = Math.max(0.05, 1.0 - 0.65 * u);
      s.mesh.scale.setScalar(shrink);
    }

    if (fx.age >= fx.duration) {
      _disposeFx(fx);
      _active.splice(i, 1);
    }
  }
}

export function clearImpacts() {
  while (_active.length) {
    _disposeFx(_active.pop());
  }
}

function _disposeFx(fx) {
  fx.alive = false;
  if (fx.group.parent) fx.group.parent.remove(fx.group);
  fx.tex.dispose();
  fx.sprite.material.dispose();
  fx.sharedGeo.dispose();
  for (const s of fx.shards) {
    s.mesh.material.dispose();
  }
}
