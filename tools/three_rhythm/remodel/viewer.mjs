import * as THREE from 'three';
import { contactWindow } from './motion.mjs';
import { GLTFLoader } from 'three/addons/loaders/GLTFLoader.js';
import { RoomEnvironment } from 'three/addons/environments/RoomEnvironment.js';
import { OrbitControls } from 'three/addons/controls/OrbitControls.js';

const pack = new URL('../../../review/three-roster/', import.meta.url);
const byId = id => document.getElementById(id);
const canvas = byId('model-canvas');
const actorSelect = byId('actor'), clipSelect = byId('clip'), play = byId('play'), time = byId('time');
const status = byId('status');
const background = '#22282a';
let renderer;
try { renderer = new THREE.WebGLRenderer({ canvas, antialias: true }); }
catch (error) {
  status.textContent = 'The model viewer requires WebGL 2. Open the roster plates for stills.';
  throw error;
}
renderer.setPixelRatio(Math.min(window.devicePixelRatio, 2));
renderer.outputColorSpace = THREE.SRGBColorSpace;
renderer.toneMapping = THREE.ACESFilmicToneMapping;
renderer.toneMappingExposure = .96;
const scene = new THREE.Scene();
scene.background = new THREE.Color(background);
const pmrem = new THREE.PMREMGenerator(renderer);
const studio = new RoomEnvironment();
scene.environment = pmrem.fromScene(studio, .04).texture;
scene.environmentIntensity = .42;
studio.dispose();
pmrem.dispose();
scene.add(new THREE.HemisphereLight(0xf5eee2, 0xbba78f, 1.75));
function light(color, intensity, position) {
  const lamp = new THREE.DirectionalLight(color, intensity);
  lamp.position.set(...position);
  scene.add(lamp);
}
light(0xffdfae, 2.3, [-3, 5, 3]);
light(0xc4e6ed, 1.45, [1.5, 2.5, -3]);
light(0xd1e0eb, .55, [3, 1.5, 2]);

const camera = new THREE.OrthographicCamera(-1, 1, 1, -1, .01, 100);
const controls = new OrbitControls(camera, canvas);
controls.maxPolarAngle = Math.PI * .91;
controls.minZoom = .25;
controls.maxZoom = 12;
controls.addEventListener('change', () => renderer.render(scene, camera));
const bounds = new THREE.Box3();
const loader = new GLTFLoader();
let current, mixer, action, clips = [], playing = false, last = 0;
let selected, compareDesign = false;
let request = 0, halfHeight = 1, width = 1, height = 1, actors;

const shadowMap = document.createElement('canvas');
shadowMap.width = shadowMap.height = 128;
const brush = shadowMap.getContext('2d');
const shade = brush.createRadialGradient(64, 64, 0, 64, 64, 64);
shade.addColorStop(0, 'rgba(0,0,0,.48)');
shade.addColorStop(.48, 'rgba(0,0,0,.26)');
shade.addColorStop(1, 'rgba(0,0,0,0)');
brush.fillStyle = shade;
brush.fillRect(0, 0, 128, 128);
const shadow = new THREE.Mesh(new THREE.PlaneGeometry(2, 2),
  new THREE.MeshBasicMaterial({ map: new THREE.CanvasTexture(shadowMap), transparent: true, depthWrite: false }));
shadow.rotation.x = -Math.PI / 2;
scene.add(shadow);

function project() {
  const aspect = width / height;
  camera.left = -halfHeight * aspect;
  camera.right = halfHeight * aspect;
  camera.top = halfHeight;
  camera.bottom = -halfHeight;
  camera.updateProjectionMatrix();
}

function frame() {
  if (!current) return;
  const size = bounds.getSize(new THREE.Vector3());
  const center = bounds.getCenter(new THREE.Vector3());
  const distance = Math.max(.5, size.length());
  // Look across quadruped flanks and down onto dorsal plates and wing membranes.
  const side = size.z > size.x * 1.15 ? 1.05 : .55;
  const above = size.y < Math.max(size.x, size.z) * .58 ? .78 : .29;
  const direction = new THREE.Vector3(side, above, 1).normalize();
  camera.position.copy(center).addScaledVector(direction, distance * 2);
  controls.target.copy(center);
  camera.zoom = 1;
  camera.near = Math.max(.001, distance / 1000);
  camera.far = distance * 25;
  camera.lookAt(center);
  camera.updateMatrixWorld();
  const right = new THREE.Vector3().setFromMatrixColumn(camera.matrixWorld, 0);
  const up = new THREE.Vector3().setFromMatrixColumn(camera.matrixWorld, 1);
  const span = axis => Math.abs(axis.x)*size.x + Math.abs(axis.y)*size.y + Math.abs(axis.z)*size.z;
  halfHeight = .55 * Math.max(span(up), span(right)*height/width, .01);
  project();
  controls.update();
  renderer.render(scene, camera);
}

function sizeRenderer(w, h) {
  width = w;
  height = h;
  renderer.setSize(w, h, false);
  project();
}
new ResizeObserver(() => {
  sizeRenderer(canvas.clientWidth || 1, canvas.clientHeight || 1);
  if (current) frame();
}).observe(canvas);

function disposeModel(root) {
  const geometries = new Set(), materials = new Set(), textures = new Set(), skeletons = new Set();
  root.traverse(node => {
    if (node.skeleton) skeletons.add(node.skeleton);
    if (!node.isMesh) return;
    geometries.add(node.geometry);
    for (const material of [].concat(node.material)) {
      materials.add(material);
      for (const value of Object.values(material)) if (value?.isTexture) textures.add(value);
    }
  });
  geometries.forEach(g => g.dispose());
  materials.forEach(m => m.dispose());
  textures.forEach(t => t.dispose());
  skeletons.forEach(s => s.dispose());
}

function pause() {
  playing = false;
  play.textContent = 'Play';
}

function seek(seconds) {
  if (!action) return;
  action.time = Math.max(0, Math.min(seconds, action.getClip().duration));
  mixer.update(0);
  time.value = action.time;
  const window = contactWindow(action.getClip().name);
  const frame = Math.min(Math.floor(action.time * 30 + 1e-5), Math.round(action.getClip().duration * 30));
  let phase = '';
  if (window) phase = (frame < window[0] ? 'Wind-up' : frame <= window[1] ? 'Contact' : 'Recovery') + ' · ';
  byId('clock').textContent = phase + action.time.toFixed(2) + ' s';
  renderer.render(scene, camera);
}

function selectClip(name) {
  pause();
  if (action) action.stop();
  const clip = THREE.AnimationClip.findByName(clips, name);
  if (!clip) throw new Error('Unknown motion ' + name);
  action = mixer.clipAction(clip);
  action.setLoop(THREE.LoopOnce, 1);
  action.clampWhenFinished = true;
  action.play();
  action.paused = true;
  byId('contact').hidden = !contactWindow(name);
  time.max = clip.duration;
  clipSelect.value = name;
  seek(0);
}

async function displayReference(actor) {
  const pane = byId('reference');
  const show = compareDesign && Boolean(actor?.concept);
  byId('compare').setAttribute('aria-pressed', String(show));
  byId('compare').textContent = show ? 'Hide comparison' : 'Compare design';
  if (!show) { pane.hidden = true; return; }
  const picture = new Image();
  picture.id = 'reference-image';
  picture.alt = actor.name + ' design reference';
  picture.src = new URL('../../../' + actor.concept, import.meta.url).href;
  await picture.decode();
  if (actor !== selected || !compareDesign) return;
  byId('reference-image').replaceWith(picture);
  pane.hidden = false;
}

byId('compare').onclick = () => {
  compareDesign = !compareDesign;
  displayReference(selected).catch(fail);
};

async function loadActor(id) {
  const ticket = ++request;
  const actor = actors.find(a => a.id === id);
  if (!actor) throw new Error('Unknown resident ' + id);
  const preferred = clipSelect.value;
  pause();
  actorSelect.value = id;
  status.textContent = 'Loading ' + actor.name + '…';
  clipSelect.disabled = play.disabled = time.disabled = byId('reset').disabled = true;
  const gltf = await loader.loadAsync(new URL('models/' + id + '.glb', pack).href);
  if (ticket !== request) { disposeModel(gltf.scene); return; }
  if (current) {
    mixer.stopAllAction();
    mixer.uncacheRoot(current);
    scene.remove(current);
    disposeModel(current);
  }
  current = gltf.scene;
  scene.add(current);
  scene.updateMatrixWorld(true);
  bounds.setFromObject(current, true);
  if (bounds.isEmpty()) throw new Error('Empty geometry for ' + id);
  const center = bounds.getCenter(new THREE.Vector3());
  const size = bounds.getSize(new THREE.Vector3());
  shadow.scale.set(Math.max(size.x * .70, .035), Math.max(size.z * .72, .035), 1);
  shadow.position.set(center.x, -.007, center.z);
  clips = gltf.animations;
  mixer = new THREE.AnimationMixer(current);
  action = undefined;
  clipSelect.replaceChildren(...clips.map(clip => new Option(clip.name.replaceAll('_', ' '), clip.name)));
  if (!clips.length) throw new Error('Missing clips for ' + id);
  selectClip(clips.some(c => c.name === preferred) ? preferred : clips[0].name);
  frame();
  byId('name').textContent = actor.name;
  const concept = byId('concept');
  selected = actor;
  byId('compare').hidden = concept.hidden = !actor.concept;
  displayReference(actor).catch(fail);
  if (actor.concept) {
    concept.href = new URL('../../../' + actor.concept, import.meta.url);
  } else concept.removeAttribute('href');
  const link = byId('model');
  link.href = new URL('models/' + id + '.glb', pack);
  link.download = id + '.glb';
  link.hidden = false;
  byId('metrics').textContent = size.y.toFixed(2) + ' m high  ·  ' + actor.triangles.toLocaleString() + ' triangles';
  clipSelect.disabled = play.disabled = time.disabled = byId('reset').disabled = false;
  status.textContent = '';
}

function fail(error) {
  console.error(error);
  status.textContent = 'Could not load the roster. ' + error.message;
}
actorSelect.onchange = () => {
  const link = new URL(location.href);
  link.searchParams.set('actor', actorSelect.value);
  history.replaceState(null, '', link);
  loadActor(actorSelect.value).catch(fail);
};
clipSelect.onchange = () => selectClip(clipSelect.value);
byId('reset').onclick = frame;
byId('contact').onclick = () => {
  pause();
  seek(contactWindow(action.getClip().name)[0] / 30);
};
time.oninput = () => { pause(); seek(Number(time.value)); };
play.onclick = () => {
  playing = !playing;
  play.textContent = playing ? 'Pause' : 'Play';
  last = performance.now();
};
renderer.setAnimationLoop(now => {
  if (playing) {
    const duration = action.getClip().duration;
    seek((action.time + Math.min(.1,(now-last)/1000)) % duration);
  }
  last = now;
});

export const ready = (async () => {
  const response = await fetch(new URL('manifest.json', pack));
  if (!response.ok) throw new Error(response.status + ' ' + response.statusText);
  actors = (await response.json()).actors.sort((a,b) => a.name.localeCompare(b.name));
  byId('catalogue').textContent = actors.length + ' active denizens';
  actorSelect.replaceChildren(...actors.map(a => new Option(a.name, a.id)));
  actorSelect.disabled = false;
  const plates = byId('plates');
  for (let i = 1; i <= Math.ceil(actors.length / 16); i++) {
    const link = document.createElement('a');
    link.href = new URL('roster-' + String(i).padStart(2, '0') + '.jpg', pack);
    link.textContent = 'Plate ' + i;
    plates.append(link, '  ');
  }
  const link = new URL(location.href);
  const requested = link.searchParams.get('actor');
  const actor = actors.find(a => a.id === requested) || actors[0];
  if (requested && requested !== actor.id) {
    link.searchParams.set('actor',actor.id);
    history.replaceState(null,'',link);
  }
  await loadActor(actor.id);
  return actors;
})();
ready.catch(fail);

// Render the exact viewport, pose and materials used for interactive inspection.
export function residentDimensions() {
  const size = bounds.getSize(new THREE.Vector3());
  return { top: bounds.max.y, bottom: bounds.min.y, width: (size.x + .5 * size.z) / Math.hypot(1, .5) };
}

export async function captureResident(id, w, h, scale) {
  await loadActor(id);
  const oldWidth = width, oldHeight = height;
  sizeRenderer(w, h);
  frame();
  if (scale) {
    // Look horizontally so that every root sits on the same row baseline.
    halfHeight = scale.span / 2;
    const target = bounds.getCenter(new THREE.Vector3());
    target.y = scale.floor + halfHeight;
    controls.target.copy(target);
    camera.position.copy(target).addScaledVector(new THREE.Vector3(.5, 0, 1).normalize(), camera.far / 10);
    project();
    controls.update();
    renderer.render(scene, camera);
  }
  const pixels = renderer.domElement.toDataURL('image/png');
  sizeRenderer(oldWidth, oldHeight);
  frame();
  return pixels;
}

// Supply posed viewport frames to the four-resident motion proof.
export async function captureAttack(id, w, h, draw) {
  await loadActor(id);
  const attack = clips.find(c => c.name.startsWith('attack_'));
  selectClip(attack.name);
  const oldWidth = width, oldHeight = height;
  const rest = bounds.clone();
  sizeRenderer(w, h);
  for (let i = 0; i <= 8; i++) {
    seek(attack.duration * i / 8);
    bounds.union(new THREE.Box3().setFromObject(current, true));
  }
  frame();
  const fps = 20, frames = Math.round(attack.duration * fps);
  for (let i = 0; i < frames; i++) {
    seek(i / fps);
    draw(renderer.domElement, i, attack.name);
  }
  bounds.copy(rest);
  sizeRenderer(oldWidth, oldHeight);
  frame();
}
