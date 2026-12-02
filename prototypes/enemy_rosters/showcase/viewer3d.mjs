import * as THREE from 'three';
import { OrbitControls } from 'three/addons/controls/OrbitControls.js';
import { GLTFLoader } from 'three/addons/loaders/GLTFLoader.js';

export const ROSTER_CATALOG = [
  {
    id: '01_sanatorium_choir',
    label: '01 · Sanatorium Choir',
    models: [
      { slug: 'suture_veiled_orderly',  name: 'Suture-Veiled Orderly',  role: 'Skirmisher' },
      { slug: 'tracheotomy_cantor',     name: 'Tracheotomy Cantor',     role: 'Ranged' },
      { slug: 'speculum_duelist',       name: 'Speculum Duelist',       role: 'Duelist' },
      { slug: 'iv_candelabra_warden',   name: 'IV-Candelabra Warden',   role: 'Brute' },
      { slug: 'conjoined_choir_matron', name: 'Conjoined Choir-Matron', role: 'Boss' },
    ],
  },
  {
    id: '02_reliquary_penitents',
    label: '02 · Reliquary Penitents',
    models: [
      { slug: 'bell_helm_flagellant',  name: 'Bell-Helm Flagellant',  role: 'Skirmisher' },
      { slug: 'thurible_cage_acolyte', name: 'Thurible-Cage Acolyte', role: 'Ranged' },
      { slug: 'rib_bolted_halberdier', name: 'Rib-Bolted Halberdier', role: 'Duelist' },
      { slug: 'iron_maiden_carrier',   name: 'Iron-Maiden Carrier',   role: 'Brute' },
      { slug: 'ossuary_confessor',     name: 'Ossuary Confessor',     role: 'Boss' },
    ],
  },
  {
    id: '03_waxwork_anatomists',
    label: '03 · Waxwork Anatomists',
    models: [
      { slug: 'articulated_ecorche',   name: 'Articulated Ecorche',   role: 'Skirmisher' },
      { slug: 'specimen_jar_injector', name: 'Specimen-Jar Injector', role: 'Ranged' },
      { slug: 'caliper_limb_dissector',name: 'Caliper-Limb Dissector',role: 'Duelist' },
      { slug: 'tallow_crowned_sawbones',name:'Tallow-Crowned Sawbones',role: 'Brute' },
      { slug: 'anatomical_venus',      name: 'The Anatomical Venus',  role: 'Boss' },
    ],
  },
  {
    id: '04_belltower_huntsmen',
    label: '04 · Belltower Huntsmen',
    models: [
      { slug: 'crooked_hood_stalker',     name: 'Crooked-Hood Stalker',     role: 'Skirmisher' },
      { slug: 'lantern_barrel_musketeer', name: 'Lantern-Barrel Musketeer', role: 'Ranged' },
      { slug: 'bone_cleaver_huntsman',    name: 'Bone-Cleaver Huntsman',    role: 'Duelist' },
      { slug: 'clapper_arm_bellringer',   name: 'Clapper-Arm Bellringer',   role: 'Brute' },
      { slug: 'first_plague_warden',      name: 'The First Plague-Warden',  role: 'Boss' },
    ],
  },
  {
    id: '05_cistern_drowned',
    label: '05 · Cistern Drowned',
    models: [
      { slug: 'shroud_bound_drifter', name: 'Shroud-Bound Drifter', role: 'Skirmisher' },
      { slug: 'phial_lung_spitter',   name: 'Phial-Lung Spitter',   role: 'Ranged' },
      { slug: 'gaff_hook_dredger',    name: 'Gaff-Hook Dredger',    role: 'Duelist' },
      { slug: 'brass_helm_diver',     name: 'Brass-Helm Diver',     role: 'Brute' },
      { slug: 'cistern_matriarch',    name: 'The Cistern Matriarch',role: 'Boss' },
    ],
  },
  {
    id: '06_vesper_bridegrooms',
    label: '06 · Vesper Bridegrooms',
    models: [
      { slug: 'veil_stitched_mourner',   name: 'Veil-Stitched Mourner',   role: 'Skirmisher' },
      { slug: 'candelabra_needle_valet', name: 'Candelabra-Needle Valet', role: 'Ranged' },
      { slug: 'split_clavicle_fencer',   name: 'Split-Clavicle Fencer',   role: 'Duelist' },
      { slug: 'coffin_lintel_pallbearer',name: 'Coffin-Lintel Pallbearer',role: 'Brute' },
      { slug: 'porcelain_bridegroom',    name: 'The Porcelain Bridegroom',role: 'Boss' },
    ],
  },
];

const CLIPS = [
  { name: 'idle',   start: 0,  count: 12, loop: true },
  { name: 'walk',   start: 12, count: 12, loop: true },
  { name: 'attack', start: 24, count: 12, loop: true },
  { name: 'guard',  start: 36, count: 12, loop: true },
  { name: 'death',  start: 48, count: 12, loop: false },
];

// Procedural 256x256 NEAREST atlas matching shared/psx_kit.mjs palette for MD3 rendering
const PALETTE = [
  [114, 42, 56], [180, 138, 74], [216, 202, 172], [74, 134, 136],
  [156, 62, 70], [202, 138, 130], [224, 190, 146], [76, 42, 66],
  [86, 92, 102], [222, 214, 204], [186, 174, 150], [244, 158, 72],
  [92, 156, 160], [36, 34, 42], [136, 98, 86], [114, 80, 58],
];

function createMd3AtlasTexture() {
  const canvas = document.createElement('canvas');
  canvas.width = 256;
  canvas.height = 256;
  const ctx = canvas.getContext('2d');
  const img = ctx.createImageData(256, 256);
  const d = img.data;
  const bayer = [
    [0, 8, 2, 10],
    [12, 4, 14, 6],
    [3, 11, 1, 9],
    [15, 7, 13, 5],
  ];
  for (let tile = 0; tile < 16; tile++) {
    const base = PALETTE[tile];
    const tx = (tile % 4) * 64;
    const ty = Math.floor(tile / 4) * 64;
    for (let ly = 0; ly < 64; ly++) {
      for (let lx = 0; lx < 64; lx++) {
        const px = tx + lx;
        const py = ty + ly;
        const n = Math.sin(lx * 12.9898 + ly * 78.233 + tile * 37.7) * 43758.5453;
        const noise = (n - Math.floor(n)) - 0.5;
        const wave = 0.08 * Math.sin(lx * 0.4 + ly * 0.3);
        const mod = 1.0 + wave + noise * 0.16;
        const dith = (bayer[py & 3][px & 3] / 16 - 0.5) * 6;
        const i = (py * 256 + px) * 4;
        for (let c = 0; c < 3; c++) {
          let v = base[c] * mod + dith;
          d[i + c] = Math.max(0, Math.min(255, Math.round(v / 8) * 8));
        }
        d[i + 3] = 255;
      }
    }
  }
  ctx.putImageData(img, 0, 0);
  const tex = new THREE.CanvasTexture(canvas);
  tex.magFilter = THREE.NearestFilter;
  tex.minFilter = THREE.NearestFilter;
  tex.colorSpace = THREE.SRGBColorSpace;
  tex.flipY = false;
  return tex;
}

// ---------------------------------------------------------------------------
// Binary Quake 3 IDP3 v15 (.md3) Parser
// ---------------------------------------------------------------------------
function readStr(dv, offset, maxLen) {
  let out = '';
  for (let i = 0; i < maxLen; i++) {
    const ch = dv.getUint8(offset + i);
    if (ch === 0) break;
    out += String.fromCharCode(ch);
  }
  return out;
}

function decodeMd3Normal(encoded) {
  const lat = ((encoded >> 8) & 0xff) * ((2 * Math.PI) / 255);
  const lng = (encoded & 0xff) * ((2 * Math.PI) / 255);
  const qx = Math.cos(lng) * Math.sin(lat);
  const qy = Math.sin(lng) * Math.sin(lat);
  const qz = Math.cos(lat);
  // Q3 Z-up -> Three.js Y-up
  return [-qy, qz, qx];
}

export function parseMD3(arrayBuffer) {
  const dv = new DataView(arrayBuffer);
  const ident = readStr(dv, 0, 4);
  const version = dv.getInt32(4, true);
  if (ident !== 'IDP3' || version !== 15) {
    throw new Error(`Invalid MD3 header: ${ident} v${version}`);
  }
  const numFrames = dv.getInt32(76, true);
  const numTags = dv.getInt32(80, true);
  const numSurfaces = dv.getInt32(84, true);
  const ofsTags = dv.getInt32(96, true);
  const ofsSurfaces = dv.getInt32(100, true);

  // Parse per-frame tags
  const tags = [];
  for (let f = 0; f < numFrames; f++) {
    const fTags = [];
    for (let t = 0; t < numTags; t++) {
      const o = ofsTags + (f * numTags + t) * 112;
      const name = readStr(dv, o, 64);
      const qx = dv.getFloat32(o + 64, true);
      const qy = dv.getFloat32(o + 68, true);
      const qz = dv.getFloat32(o + 72, true);
      // Q3 (32 units/m) -> Three.js metres
      const origin = new THREE.Vector3(-qy / 32, qz / 32, qx / 32);
      const axes = [];
      for (let r = 0; r < 3; r++) {
        const ax = dv.getFloat32(o + 76 + (r * 3 + 0) * 4, true);
        const ay = dv.getFloat32(o + 76 + (r * 3 + 1) * 4, true);
        const az = dv.getFloat32(o + 76 + (r * 3 + 2) * 4, true);
        axes.push(new THREE.Vector3(-ay, az, ax).normalize());
      }
      fTags.push({ name, origin, axes });
    }
    tags.push(fTags);
  }

  // Parse first surface
  const so = ofsSurfaces;
  const numVerts = dv.getInt32(so + 80, true);
  const numTris = dv.getInt32(so + 84, true);
  const ofsTris = so + dv.getInt32(so + 88, true);
  const ofsSt = so + dv.getInt32(so + 96, true);
  const ofsXyz = so + dv.getInt32(so + 100, true);

  const indices = new Uint32Array(numTris * 3);
  for (let i = 0; i < numTris * 3; i++) {
    indices[i] = dv.getInt32(ofsTris + i * 4, true);
  }

  const uvs = new Float32Array(numVerts * 2);
  for (let v = 0; v < numVerts; v++) {
    uvs[v * 2 + 0] = dv.getFloat32(ofsSt + v * 8 + 0, true);
    uvs[v * 2 + 1] = dv.getFloat32(ofsSt + v * 8 + 4, true);
  }

  const framePositions = [];
  const frameNormals = [];
  const scale = 1 / (64 * 32); // int16 / 64 -> Q3 units, / 32 -> metres
  for (let f = 0; f < numFrames; f++) {
    const pos = new Float32Array(numVerts * 3);
    const nrm = new Float32Array(numVerts * 3);
    const base = ofsXyz + f * numVerts * 8;
    for (let v = 0; v < numVerts; v++) {
      const qx = dv.getInt16(base + v * 8 + 0, true);
      const qy = dv.getInt16(base + v * 8 + 2, true);
      const qz = dv.getInt16(base + v * 8 + 4, true);
      const encN = dv.getUint16(base + v * 8 + 6, true);
      pos[v * 3 + 0] = -qy * scale;
      pos[v * 3 + 1] = qz * scale;
      pos[v * 3 + 2] = qx * scale;
      const [nx, ny, nz] = decodeMd3Normal(encN);
      nrm[v * 3 + 0] = nx;
      nrm[v * 3 + 1] = ny;
      nrm[v * 3 + 2] = nz;
    }
    framePositions.push(pos);
    frameNormals.push(nrm);
  }

  return { numFrames, numTags, numSurfaces, numVerts, numTris, indices, uvs, framePositions, frameNormals, tags };
}

// ---------------------------------------------------------------------------
// Interactive Viewer Boot (runs only in browser DOM)
// ---------------------------------------------------------------------------
if (typeof document !== 'undefined') {
  const stageEl = document.getElementById('stage');
  const rosterSel = document.getElementById('rosterSelect');
  const modelListEl = document.getElementById('modelList');
  const modeGlbBtn = document.getElementById('modeGlb');
  const modeMd3Btn = document.getElementById('modeMd3');
  const glbControls = document.getElementById('glbControls');
  const md3Controls = document.getElementById('md3Controls');
  const clipButtonsEl = document.getElementById('clipButtons');
  const playBtn = document.getElementById('playToggle');
  const speedSlider = document.getElementById('speedSlider');
  const speedVal = document.getElementById('speedVal');
  const frameSlider = document.getElementById('frameSlider');
  const frameVal = document.getElementById('frameVal');
  const chkSkeleton = document.getElementById('chkSkeleton');
  const chkWireframe = document.getElementById('chkWireframe');
  const chkTags = document.getElementById('chkTags');
  const chkPsxRes = document.getElementById('chkPsxRes');
  const metaStatsEl = document.getElementById('metaStats');
  const refContactImg = document.getElementById('refContactImg');
  const refContactLink = document.getElementById('refContactLink');
  const refLineupImg = document.getElementById('refLineupImg');
  const refLineupLink = document.getElementById('refLineupLink');
  const dlGlb = document.getElementById('dlGlb');
  const dlMd3 = document.getElementById('dlMd3');

  const renderer = new THREE.WebGLRenderer({ antialias: false, preserveDrawingBuffer: false });
  renderer.setClearColor(0x0b0e10, 1);
  renderer.outputColorSpace = THREE.SRGBColorSpace;
  stageEl.appendChild(renderer.domElement);

  const scene = new THREE.Scene();
  scene.fog = new THREE.FogExp2(0x0b0e10, 0.09);

  const camera = new THREE.PerspectiveCamera(42, 1, 0.05, 50);
  camera.position.set(1.65, 1.45, 2.75);

  const controls = new OrbitControls(camera, renderer.domElement);
  controls.target.set(0, 1.05, 0);
  controls.enableDamping = true;
  controls.dampingFactor = 0.08;
  controls.update();

  // Vesper Ossuary candlelight + cool infirmary teal rim lighting
  const hemi = new THREE.HemisphereLight(0x527a7e, 0x1c1416, 0.65);
  scene.add(hemi);
  const candle = new THREE.DirectionalLight(0xffb56b, 2.1);
  candle.position.set(2.4, 3.6, 2.8);
  scene.add(candle);
  const tealRim = new THREE.DirectionalLight(0x5ab2b8, 1.35);
  tealRim.position.set(-2.8, 2.6, -2.2);
  scene.add(tealRim);

  // 2.0 m square dungeon grid floor
  const grid = new THREE.GridHelper(6, 6, 0x7d6235, 0x263136);
  scene.add(grid);

  const modelRoot = new THREE.Group();
  scene.add(modelRoot);

  const gltfLoader = new GLTFLoader();
  const md3AtlasTex = createMd3AtlasTexture();

  let state = {
    rosterIdx: 0,
    modelIdx: 0,
    mode: 'glb', // 'glb' | 'md3'
    clipIdx: 0,
    playing: true,
    speed: 1.0,
    frameFloat: 0,
    glbObj: null,
    skelHelper: null,
    md3Data: null,
    md3Mesh: null,
    tagGroup: null,
  };

  function resizeRenderer() {
    const w = stageEl.clientWidth || 800;
    const h = stageEl.clientHeight || 560;
    camera.aspect = w / h;
    camera.updateProjectionMatrix();
    if (chkPsxRes.checked) {
      renderer.setPixelRatio(1);
      renderer.setSize(320, 240, false);
      renderer.domElement.style.width = '100%';
      renderer.domElement.style.height = '100%';
      renderer.domElement.classList.add('pixelated');
    } else {
      renderer.setPixelRatio(Math.min(window.devicePixelRatio || 1, 2));
      renderer.setSize(w, h, false);
      renderer.domElement.style.width = '100%';
      renderer.domElement.style.height = '100%';
      renderer.domElement.classList.remove('pixelated');
    }
  }
  window.addEventListener('resize', resizeRenderer);

  function clearCurrentModel() {
    while (modelRoot.children.length > 0) {
      modelRoot.remove(modelRoot.children[0]);
    }
    state.glbObj = null;
    state.skelHelper = null;
    state.md3Data = null;
    state.md3Mesh = null;
    state.tagGroup = null;
  }

  function applyWireframe() {
    const wf = chkWireframe.checked;
    modelRoot.traverse((o) => {
      if (o.isMesh && o.material) {
        o.material.wireframe = wf;
      }
    });
  }

  function updateMd3Frame(fFloat) {
    if (!state.md3Data || !state.md3Mesh) return;
    const d = state.md3Data;
    const clip = CLIPS[state.clipIdx];
    const rel = fFloat - clip.start;
    const f0 = clip.start + (Math.floor(rel) % clip.count);
    const f1 = clip.loop
      ? clip.start + ((Math.floor(rel) + 1) % clip.count)
      : Math.min(clip.start + clip.count - 1, f0 + 1);
    const alpha = rel - Math.floor(rel);

    const p0 = d.framePositions[f0], p1 = d.framePositions[f1];
    const n0 = d.frameNormals[f0], n1 = d.frameNormals[f1];
    const posArr = state.md3Mesh.geometry.attributes.position.array;
    const nrmArr = state.md3Mesh.geometry.attributes.normal.array;
    const invA = 1 - alpha;
    for (let i = 0; i < posArr.length; i++) {
      posArr[i] = p0[i] * invA + p1[i] * alpha;
      nrmArr[i] = n0[i] * invA + n1[i] * alpha;
    }
    state.md3Mesh.geometry.attributes.position.needsUpdate = true;
    state.md3Mesh.geometry.attributes.normal.needsUpdate = true;

    // Update tag axes gizmos
    if (state.tagGroup) {
      state.tagGroup.visible = chkTags.checked;
      const t0 = d.tags[f0], t1 = d.tags[f1];
      for (let t = 0; t < state.tagGroup.children.length; t++) {
        const g = state.tagGroup.children[t];
        g.position.lerpVectors(t0[t].origin, t1[t].origin, alpha);
      }
    }
  }

  async function loadActiveModel() {
    clearCurrentModel();
    const roster = ROSTER_CATALOG[state.rosterIdx];
    const entry = roster.models[state.modelIdx];
    const glbUrl = `../${roster.id}/models/${entry.slug}.glb`;
    const md3Url = `../${roster.id}/models/${entry.slug}.md3`;

    refContactImg.src = `../${roster.id}/models_contact.png`;
    refContactLink.href = `../${roster.id}/models_contact.png`;
    refLineupImg.src = `../${roster.id}/lineup.png`;
    refLineupLink.href = `../${roster.id}/lineup.png`;
    dlGlb.href = glbUrl;
    dlMd3.href = md3Url;

    metaStatsEl.textContent = `Loading ${entry.name} (${state.mode.toUpperCase()})…`;

    if (state.mode === 'glb') {
      gltfLoader.load(
        glbUrl,
        (gltf) => {
          const root = gltf.scene;
          let tris = 0;
          let bones = 0;
          root.traverse((o) => {
            if (o.isMesh) {
              const g = o.geometry;
              tris += g.index ? g.index.count / 3 : g.attributes.position.count / 3;
              if (o.material && o.material.map) {
                o.material.map.magFilter = THREE.NearestFilter;
                o.material.map.minFilter = THREE.NearestFilter;
                o.material.map.needsUpdate = true;
              }
            }
            if (o.isBone) bones++;
          });
          modelRoot.add(root);
          state.glbObj = root;

          const skel = new THREE.SkeletonHelper(root);
          skel.visible = chkSkeleton.checked;
          modelRoot.add(skel);
          state.skelHelper = skel;

          applyWireframe();
          const bb = new THREE.Box3().setFromObject(root);
          const sz = bb.getSize(new THREE.Vector3());
          metaStatsEl.innerHTML =
            `<strong>${entry.name}</strong> · ${entry.role}<br>` +
            `Format: <b>Rigged T-Pose GLB</b> · ${Math.round(tris)} tris · ${bones} joints<br>` +
            `Bounds: ${sz.x.toFixed(2)} × ${sz.y.toFixed(2)} × ${sz.z.toFixed(2)} m · NEAREST 256px atlas`;
        },
        undefined,
        (err) => {
          metaStatsEl.textContent = `Failed to load GLB: ${err.message || err}`;
        }
      );
    } else {
      try {
        const res = await fetch(md3Url);
        if (!res.ok) throw new Error(`HTTP ${res.status}`);
        const buf = await res.arrayBuffer();
        const data = parseMD3(buf);
        state.md3Data = data;

        const geo = new THREE.BufferGeometry();
        geo.setAttribute('position', new THREE.BufferAttribute(new Float32Array(data.framePositions[0]), 3));
        geo.setAttribute('normal', new THREE.BufferAttribute(new Float32Array(data.frameNormals[0]), 3));
        geo.setAttribute('uv', new THREE.BufferAttribute(data.uvs, 2));
        geo.setIndex(new THREE.BufferAttribute(data.indices, 1));

        const mat = new THREE.MeshStandardMaterial({
          map: md3AtlasTex,
          roughness: 0.86,
          metalness: 0.14,
          side: THREE.DoubleSide,
        });
        const mesh = new THREE.Mesh(geo, mat);
        modelRoot.add(mesh);
        state.md3Mesh = mesh;

        // Tag axes gizmos (head=cyan, weapon=amber, weakpoint=crimson)
        const tagGroup = new THREE.Group();
        const tagColors = [0x6fd8e0, 0xf2b154, 0xe04856];
        for (let t = 0; t < data.numTags; t++) {
          const g = new THREE.Group();
          g.add(new THREE.AxesHelper(0.18));
          const dot = new THREE.Mesh(
            new THREE.OctahedronGeometry(0.032, 0),
            new THREE.MeshBasicMaterial({ color: tagColors[t % tagColors.length] })
          );
          g.add(dot);
          tagGroup.add(g);
        }
        tagGroup.visible = chkTags.checked;
        modelRoot.add(tagGroup);
        state.tagGroup = tagGroup;

        const clip = CLIPS[state.clipIdx];
        state.frameFloat = clip.start;
        updateMd3Frame(state.frameFloat);
        applyWireframe();

        const tagList = data.tags[0].map((t) => t.name).join(', ');
        metaStatsEl.innerHTML =
          `<strong>${entry.name}</strong> · ${entry.role}<br>` +
          `Format: <b>Animated MD3 (IDP3 v15)</b> · ${data.numTris} tris · ${data.numFrames} frames<br>` +
          `Tags: ${tagList}`;
      } catch (err) {
        metaStatsEl.textContent = `Failed to load MD3: ${err.message || err}`;
      }
    }
  }

  function renderModelList() {
    modelListEl.innerHTML = '';
    const roster = ROSTER_CATALOG[state.rosterIdx];
    roster.models.forEach((m, idx) => {
      const btn = document.createElement('button');
      btn.type = 'button';
      btn.className = 'model-btn' + (idx === state.modelIdx ? ' active' : '');
      btn.innerHTML = `<span>${m.name}</span><small>${m.role}</small>`;
      btn.addEventListener('click', () => {
        state.modelIdx = idx;
        renderModelList();
        loadActiveModel();
      });
      modelListEl.appendChild(btn);
    });
  }

  function renderClips() {
    clipButtonsEl.innerHTML = '';
    CLIPS.forEach((c, idx) => {
      const btn = document.createElement('button');
      btn.type = 'button';
      btn.className = 'pill-btn' + (idx === state.clipIdx ? ' active' : '');
      btn.textContent = c.name;
      btn.addEventListener('click', () => {
        state.clipIdx = idx;
        state.frameFloat = c.start;
        frameSlider.value = String(c.start);
        frameVal.textContent = String(c.start);
        renderClips();
        updateMd3Frame(state.frameFloat);
      });
      clipButtonsEl.appendChild(btn);
    });
  }

  function setMode(mode) {
    state.mode = mode;
    modeGlbBtn.classList.toggle('active', mode === 'glb');
    modeMd3Btn.classList.toggle('active', mode === 'md3');
    glbControls.style.display = mode === 'glb' ? 'block' : 'none';
    md3Controls.style.display = mode === 'md3' ? 'block' : 'none';
    loadActiveModel();
  }

  // Populate roster dropdown
  ROSTER_CATALOG.forEach((r, idx) => {
    const opt = document.createElement('option');
    opt.value = String(idx);
    opt.textContent = r.label;
    rosterSel.appendChild(opt);
  });

  // Support URL query params (?roster=01_sanatorium_choir&model=speculum_duelist&mode=md3)
  const params = new URLSearchParams(window.location.search);
  const qRoster = params.get('roster');
  if (qRoster) {
    const ri = ROSTER_CATALOG.findIndex((r) => r.id === qRoster);
    if (ri >= 0) state.rosterIdx = ri;
  }
  const qModel = params.get('model');
  if (qModel) {
    const mi = ROSTER_CATALOG[state.rosterIdx].models.findIndex((m) => m.slug === qModel);
    if (mi >= 0) state.modelIdx = mi;
  }
  if (params.get('mode') === 'md3') state.mode = 'md3';
  rosterSel.value = String(state.rosterIdx);

  rosterSel.addEventListener('change', () => {
    state.rosterIdx = Number(rosterSel.value);
    state.modelIdx = 0;
    renderModelList();
    loadActiveModel();
  });
  modeGlbBtn.addEventListener('click', () => setMode('glb'));
  modeMd3Btn.addEventListener('click', () => setMode('md3'));
  chkSkeleton.addEventListener('change', () => {
    if (state.skelHelper) state.skelHelper.visible = chkSkeleton.checked;
  });
  chkWireframe.addEventListener('change', applyWireframe);
  chkTags.addEventListener('change', () => {
    if (state.tagGroup) state.tagGroup.visible = chkTags.checked;
  });
  chkPsxRes.addEventListener('change', resizeRenderer);
  playBtn.addEventListener('click', () => {
    state.playing = !state.playing;
    playBtn.textContent = state.playing ? 'Pause' : 'Play';
  });
  speedSlider.addEventListener('input', () => {
    state.speed = Number(speedSlider.value);
    speedVal.textContent = `${state.speed.toFixed(2)}×`;
  });
  frameSlider.addEventListener('input', () => {
    const f = Number(frameSlider.value);
    const ci = CLIPS.findIndex((c) => f >= c.start && f < c.start + c.count);
    if (ci >= 0 && ci !== state.clipIdx) {
      state.clipIdx = ci;
      renderClips();
    }
    state.frameFloat = f;
    frameVal.textContent = String(f);
    updateMd3Frame(f);
  });

  renderModelList();
  renderClips();
  resizeRenderer();
  setMode(state.mode);

  let lastTime = performance.now();
  function animate(now) {
    requestAnimationFrame(animate);
    const dt = Math.min(0.1, (now - lastTime) / 1000);
    lastTime = now;

    if (state.mode === 'md3' && state.md3Data && state.playing) {
      const clip = CLIPS[state.clipIdx];
      state.frameFloat += dt * 12 * state.speed;
      if (state.frameFloat >= clip.start + clip.count) {
        state.frameFloat = clip.loop ? clip.start + ((state.frameFloat - clip.start) % clip.count) : clip.start + clip.count - 0.001;
      }
      const disp = Math.floor(state.frameFloat);
      frameSlider.value = String(disp);
      frameVal.textContent = String(disp);
      updateMd3Frame(state.frameFloat);
    }

    controls.update();
    renderer.render(scene, camera);
  }
  requestAnimationFrame(animate);
}
