import * as THREE from 'three';
import { GLTFLoader } from 'three/addons/loaders/GLTFLoader.js';
import { OrbitControls } from 'three/addons/controls/OrbitControls.js';
import { RoomEnvironment } from 'three/addons/environments/RoomEnvironment.js';

export const packURL = new URL('../../../review/three-equipment/', import.meta.url);
const loader = new GLTFLoader();

function release(root) {
  const geometry = new Set(), materials = new Set(), textures = new Set(), skeletons = new Set();
  root.traverse(node => {
    if (!node.isMesh) return;
    geometry.add(node.geometry);
    if (node.skeleton) skeletons.add(node.skeleton);
    for (const mat of [].concat(node.material)) {
      materials.add(mat);
      for (const value of Object.values(mat)) if (value?.isTexture) textures.add(value);
    }
  });
  geometry.forEach(x => x.dispose());
  materials.forEach(x => x.dispose());
  textures.forEach(x => x.dispose());
  skeletons.forEach(x => x.dispose());
}

export class EquipmentStage {
  constructor(canvas) {
    this.canvas = canvas;
    this.renderer = new THREE.WebGLRenderer({ canvas, antialias:true });
    this.renderer.setPixelRatio(Math.min(devicePixelRatio, 2));
    this.renderer.outputColorSpace = THREE.SRGBColorSpace;
    this.renderer.toneMapping = THREE.ACESFilmicToneMapping;
    this.renderer.toneMappingExposure = .98;
    this.scene = new THREE.Scene();
    this.scene.background = new THREE.Color('#22282a');
    const pmrem = new THREE.PMREMGenerator(this.renderer), room = new RoomEnvironment();
    this.scene.environment = pmrem.fromScene(room, .04).texture;
    this.scene.environmentIntensity = .50;
    room.dispose();
    pmrem.dispose();
    this.scene.add(new THREE.HemisphereLight(0xf7ecdb,0xada998,1.55));
    for (const [colour, strength, position] of [
      [0xffdcad,2.2,[3,5,-4]],[0xd4eff7,1.65,[-3,3,2]],[0xe7ddd4,.8,[-3,1,-2]],
    ]) {
      const lamp = new THREE.DirectionalLight(colour,strength);
      lamp.position.set(...position);
      this.scene.add(lamp);
    }
    const stamp = document.createElement('canvas');
    stamp.width = stamp.height = 128;
    const ctx = stamp.getContext('2d');
    const shade = ctx.createRadialGradient(64,64,0,64,64,64);
    shade.addColorStop(0,'rgba(0,0,0,.40)');
    shade.addColorStop(.55,'rgba(0,0,0,.19)');
    shade.addColorStop(1,'rgba(0,0,0,0)');
    ctx.fillStyle = shade;
    ctx.fillRect(0,0,128,128);
    this.shadow = new THREE.Mesh(new THREE.PlaneGeometry(2,2), new THREE.MeshBasicMaterial({
      map:new THREE.CanvasTexture(stamp),transparent:true,depthWrite:false,
    }));
    this.shadow.rotation.x = -Math.PI/2;
    this.scene.add(this.shadow);
    this.camera = new THREE.OrthographicCamera(-1,1,1,-1,.01,100);
    this.controls = new OrbitControls(this.camera,canvas);
    this.controls.minZoom = .15;
    this.controls.maxZoom = 18;
    this.controls.addEventListener('change',() => this.render());
    this.group = new THREE.Group();
    this.scene.add(this.group);
    this.bounds = new THREE.Box3();
    this.loaded = [];
    this.bare = null;
    this.bareBones = new Map();
    this.armBones = new Map();
    this.generation = 0;
    this.duration = 0;
    this.width = this.height = 1;
    this.halfHeight = 1;
  }

  render() { this.renderer.render(this.scene,this.camera); }

  size(w,h) {
    this.width = Math.max(w,1);
    this.height = Math.max(h,1);
    this.renderer.setSize(this.width,this.height,false);
    this.project();
  }

  project() {
    const cam = this.camera, span = this.halfHeight, aspect = this.width / this.height;
    cam.left = -span*aspect;
    cam.right = span*aspect;
    cam.top = span;
    cam.bottom = -span;
    cam.updateProjectionMatrix();
  }

  async load(assets, category) {
    const ticket = ++this.generation;
    const next = await Promise.all(assets.map(async record => {
      const gltf = await loader.loadAsync(new URL(record.file || 'models/'+record.id+'.glb',packURL).href);
      return { root:gltf.scene, clips:gltf.animations, mixer:new THREE.AnimationMixer(gltf.scene), record };
    }));
    if (ticket !== this.generation) {
      next.forEach(item => release(item.root));
      return false;
    }
    for (const item of this.loaded) {
      item.mixer.stopAllAction();
      item.mixer.uncacheRoot(item.root);
      this.group.remove(item.root);
      release(item.root);
    }
    this.loaded = next;
    this.armBones.clear();
    this.wantBare = false;
    if (this.bare) this.bare.visible = false;
    const sleeves = next.find(item => item.record.slot === 'arms');
    sleeves?.root.traverse(node => {
      if (node.isBone) this.armBones.set(node.userData.name || node.name,node);
    });
    this.category = category;
    for (const item of next) this.group.add(item.root);
    this.group.updateMatrixWorld(true);
    this.bounds.setFromObject(this.group,true);
    this.clips = [...new Set(next.flatMap(item => item.clips.map(c => c.name)))];
    this.duration = 0;
    this.shadow.visible = next.length > 0 && (category === 'armour' || category === 'item');
    if (next.length) {
      const size = this.bounds.getSize(new THREE.Vector3()), mid = this.bounds.getCenter(new THREE.Vector3());
      this.shadow.position.set(mid.x,this.bounds.min.y - Math.max(.001,size.y*.004),mid.z);
      this.shadow.scale.set(Math.max(size.x*.78,.03),Math.max(size.z*.80,.03),1);
      this.frame();
    } else this.render();
    return true;
  }

  async showHands(show) {
    this.wantBare = show;
    if (show && !this.bare) {
      if (!this.bareRequest) {
        const url = new URL('../../../player/arms.glb',import.meta.url);
        this.bareRequest = loader.loadAsync(url.href).then(gltf => {
          this.bare = gltf.scene;
          this.bare.visible = false;
          this.bare.traverse(node => {
            if (node.isBone) this.bareBones.set(node.userData.name || node.name,{
              node,position:node.position.clone(),rotation:node.quaternion.clone(),scale:node.scale.clone(),
            });
          });
          this.scene.add(this.bare);
        }).catch(error => { this.bareRequest = null; throw error; });
      }
      await this.bareRequest;
    }
    if (this.bare) {
      this.bare.visible = this.wantBare;
      if (this.bare.visible) this.poseHands();
    }
    this.render();
  }

  poseHands() {
    if (!this.bare?.visible) return;
    for (const [name,bind] of this.bareBones) {
      const source = this.armBones.get(name);
      bind.node.position.copy(source?.position || bind.position);
      bind.node.quaternion.copy(source?.quaternion || bind.rotation);
      bind.node.scale.copy(source?.scale || bind.scale);
    }
    this.bare.updateMatrixWorld(true);
  }

  framePalm(side) {
    const wrist = this.bareBones.get('Wrist.'+side).node, palm = this.bareBones.get('Palm.'+side).node;
    const center = palm.getWorldPosition(new THREE.Vector3());
    const forward = center.clone().sub(wrist.getWorldPosition(new THREE.Vector3())).normalize();
    center.addScaledVector(forward,.025);
    const top = new THREE.Vector3(0,1,0).transformDirection(palm.matrixWorld);
    const across = new THREE.Vector3(side==='R'?1:-1,0,0).transformDirection(palm.matrixWorld);
    const eye = top.clone().multiplyScalar(1.8).addScaledVector(across,.60).addScaledVector(forward,.60).normalize();
    this.camera.up.copy(forward).negate();
    this.camera.position.copy(center).addScaledVector(eye,1);
    this.controls.target.copy(center);
    this.camera.near = .001;
    this.camera.far = 8;
    this.camera.zoom = 1;
    this.halfHeight = .148;
    this.project();
    this.controls.update();
    this.render();
  }

  wristFitError() {
    let error = 0;
    const categories = ['UpperArm','Forearm','Wrist','Palm'];
    for (const side of ['L','R']) for (const stem of categories) {
      const key = stem+'.'+side;
      const a = this.armBones.get(key), b = this.bareBones.get(key)?.node;
      if (!a || !b) throw new Error('Missing fitting joint '+key);
      const position = a.getWorldPosition(new THREE.Vector3());
      error = Math.max(error,position.distanceTo(b.getWorldPosition(new THREE.Vector3())));
    }
    return error;
  }

  frame(grip = null) {
    if (!this.loaded.length && !this.bare?.visible) return;
    const cam = this.camera, isWeapon = this.category === 'melee' || this.category === 'ranged';
    const box = this.bounds.clone();
    if (this.bare?.visible) box.expandByObject(this.bare,true);
    const size = box.getSize(new THREE.Vector3()), center = box.getCenter(new THREE.Vector3());
    const scale = Math.max(size.length(),.01);
    // Show the handle and barrel broadside. The canted camera also gives a
    // straight blade room along the diagonal of the inventory card.
    const item = this.loaded[0];
    const eye = isWeapon ? new THREE.Vector3(1,.48,.32) :
      this.category === 'armour' ? new THREE.Vector3(-.42,.13,-1) : new THREE.Vector3(.55,.72,1);
    cam.up.set(0,1,isWeapon ? .22 : 0).normalize();
    if (this.category === 'melee') {
      let combat;
      item.root.traverse(node => { if (node.userData.vesperCombat) combat = node.userData.vesperCombat; });
      const axis = item.record.supportGrip || combat?.strikeFace?.center;
      if (axis && Math.hypot(axis[1],axis[2]) > .001) {
        // The artist's blade plane spans the strike axis and transverse guard.
        // See the face of the quill, hook and wheel, including reverse grips.
        const blade = new THREE.Vector3(0,axis[1],axis[2]).normalize();
        eye.set(0,-blade.z,blade.y);
        if (eye.y < 0) eye.negate();
        eye.x = .26;
        eye.addScaledVector(blade,.12);
        cam.up.copy(blade).multiplyScalar(.76);
        cam.up.x = -.65;
        cam.up.normalize();
      }
    } else if (this.category === 'ranged' && item.record.family === 'crossbow') {
      eye.set(.80,1.28,.56);
    } else if (this.category==='item' && item.record.id.startsWith('round_')) {
      // Read the load by the projectile's tip. Caskets face their own open front.
      eye.set(.88,.43,-.64);
    }
    if (grip) {
      const position = grip === 'support' ? item.record.supportGrip : item.record.grip;
      if (Array.isArray(position)) center.fromArray(position);
      else {
        const marker = item.root.getObjectByName('Grip');
        if (marker) marker.getWorldPosition(center);
        else center.set(0,0,0);
      }
    }
    eye.normalize();
    cam.position.copy(center).addScaledVector(eye,scale * 2.5);
    this.controls.target.copy(center);
    cam.near = Math.max(.0001,scale/2000);
    cam.far = scale*30;
    cam.zoom = 1;
    cam.lookAt(center);
    cam.updateMatrixWorld();
    if (grip) this.halfHeight = Math.min(scale*.55,Math.max(.095,Math.min(.20,scale*.22)));
    else {
      // Fit the occupied projected geometry, including thin diagonal blades.
      const right = new THREE.Vector3().setFromMatrixColumn(cam.matrixWorld,0);
      const up = new THREE.Vector3().setFromMatrixColumn(cam.matrixWorld,1);
      const v = new THREE.Vector3();
      let left=Infinity,low=Infinity,high=-Infinity,end=-Infinity;
      const fit = node => {
        if (!node.isMesh) return;
        const count = node.geometry.attributes.position.count;
        for (let i=0;i<count;i++) {
          node.getVertexPosition(i,v).applyMatrix4(node.matrixWorld).sub(center);
          const u=v.dot(right), t=v.dot(up);
          left=Math.min(left,u);end=Math.max(end,u);low=Math.min(low,t);high=Math.max(high,t);
        }
      };
      this.group.traverse(fit);
      if (this.bare?.visible) this.bare.traverse(fit);
      const correction = right.multiplyScalar((left+end)*.5).addScaledVector(up,(low+high)*.5);
      cam.position.add(correction);
      this.controls.target.add(correction);
      this.halfHeight = Math.max(.008,(high-low)*.56,(end-left)*.56*this.height/this.width);
    }
    this.project();
    this.controls.update();
    this.render();
  }

  motion(name) {
    this.duration = 0;
    for (const item of this.loaded) {
      item.mixer.stopAllAction();
      const clip = THREE.AnimationClip.findByName(item.clips,name);
      item.action = clip ? item.mixer.clipAction(clip) : null;
      if (!clip) continue;
      item.action.reset().setLoop(THREE.LoopOnce,1).play();
      item.action.clampWhenFinished = item.action.paused = true;
      this.duration = Math.max(clip.duration,this.duration);
    }
    this.seek(0);
  }

  seek(time) {
    for (const item of this.loaded) {
      if (!item.action) continue;
      item.action.time = Math.min(time,item.action.getClip().duration);
      item.mixer.update(0);
    }
    this.group.updateMatrixWorld(true);
    this.poseHands();
    this.render();
  }
}
