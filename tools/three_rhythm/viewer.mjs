import * as THREE from 'three';
import { GLTFLoader } from 'three/addons/loaders/GLTFLoader.js';

const $ = id => document.getElementById(id);
const actors = $('actor'), slider = $('frame'), play = $('play'), contact = $('contact');
const canvas = document.querySelector('canvas');

async function start() {
  const renderer = new THREE.WebGLRenderer({ canvas, antialias: true });
  renderer.setPixelRatio(Math.min(devicePixelRatio, 2));
  renderer.setScissorTest(true);
  const response = await fetch('../../combat/attacks.json');
  if (!response.ok) throw new Error('Could not read the attack manifest.');
  const { actors: manifest } = await response.json();
  const cache = new Map();
  const loader = new GLTFLoader();
  let views = [], attack, playing = false, epoch = 0;

  async function makeView(url, clipName) {
    const gltf = await loader.loadAsync(url);
    const scene = new THREE.Scene();
    scene.background = new THREE.Color(0x20252a);
    scene.add(gltf.scene, new THREE.HemisphereLight(0xe6f7ff, 0xc59687, 2.1));
    const key = new THREE.DirectionalLight(0xffdfab, 3);
    key.position.set(2, 4, 3);
    scene.add(key);
    const ground = new THREE.GridHelper(6, 12, 0x777465, 0x454a49);
    ground.position.y = -0.014;
    scene.add(ground);
    const bounds = new THREE.Box3().setFromObject(gltf.scene, true);
    const center = bounds.getCenter(new THREE.Vector3());
    const radius = bounds.getSize(new THREE.Vector3()).length() * .55;
    const camera = new THREE.OrthographicCamera(-1, 1, 1, -1, .02, 30);
    camera.position.copy(center).add(new THREE.Vector3(2.4, 1.15, 4));
    camera.lookAt(center);
    const mixer = new THREE.AnimationMixer(gltf.scene);
    const action = mixer.clipAction(THREE.AnimationClip.findByName(gltf.animations, clipName));
    action.setLoop(THREE.LoopOnce, 1);
    action.clampWhenFinished = true;
    action.play();
    return { scene, camera, radius, mixer, action };
  }

  let previousWidth = 0, previousHeight = 0;
  function draw(frame) {
    const w = canvas.clientWidth, h = canvas.clientHeight;
    if (w !== previousWidth || h !== previousHeight) {
      renderer.setSize(w, h, false);
      previousWidth = w;
      previousHeight = h;
    }
    const mid = Math.floor(w / 2);
    views.forEach(({ scene, camera, radius, mixer, action }, i) => {
      action.paused = true;
      action.time = frame / 30;
      mixer.update(0);
      const width = i ? w - mid : mid;
      const aspect = width / h;
      camera.top = radius / Math.min(1, aspect);
      camera.bottom = -camera.top;
      camera.right = camera.top * aspect;
      camera.left = -camera.right;
      camera.updateProjectionMatrix();
      renderer.setViewport(i * mid, 0, width, h);
      renderer.setScissor(i * mid, 0, width, h);
      renderer.render(scene, camera);
    });
    slider.value = Math.floor(frame);
    const [first, last] = attack.activeFrames;
    const phase = frame < first ? 'Wind-up' : frame <= last ? 'Contact' : 'Recovery';
    $('phase').textContent = phase + ' · ' + Math.floor(frame);
  }

  function pause() { playing = false; play.textContent = 'Play'; }
  async function select() {
    const id = actors.value;
    actors.disabled = play.disabled = contact.disabled = slider.disabled = true;
    pause();
    $('status').textContent = 'Loading rigs…';
    attack = manifest[id].attack;
    if (!cache.has(id)) {
      const asset = 'assets/enemies/' + id + '.glb';
      const variants = await Promise.all(['../../', '../../build/three-rhythm/'].map(
        root => makeView(root + asset, attack.clip)));
      cache.set(id, variants);
    }
    views = cache.get(id);
    slider.max = attack.recoveryFrames[1];
    draw(Number(slider.value));
    $('status').textContent = '';
    actors.disabled = play.disabled = contact.disabled = slider.disabled = false;
  }
  function fail(error) {
    $('status').textContent = 'Unable to load the study. Generate build/three-rhythm as described in the README. ' + error.message;
  }
  actors.onchange = () => select().catch(fail);
  slider.oninput = () => { pause(); draw(Number(slider.value)); };
  contact.onclick = () => { pause(); draw(attack.activeFrames[0]); };
  play.onclick = () => {
    if (playing) { pause(); return; }
    playing = true;
    play.textContent = 'Pause';
    epoch = performance.now() - Number(slider.value) / 30 * 1000;
  };
  new ResizeObserver(() => { if (views.length) draw(Number(slider.value)); }).observe(canvas);
  renderer.setAnimationLoop(time => {
    if (playing) draw(((time - epoch) / 1000 * 30) % (Number(slider.max) + 1));
  });
  await select();
}
start().catch(error => { $('status').textContent = 'Study unavailable. ' + error.message; });
