import * as THREE from 'three';
import { sampleOrdinary, visitorDistrict } from './encounter-pool.mjs';
import { GLTFLoader } from 'three/addons/loaders/GLTFLoader.js';
import { OrbitControls } from 'three/addons/controls/OrbitControls.js';
import { RoomEnvironment } from 'three/addons/environments/RoomEnvironment.js';

const $ = id => document.getElementById(id);
const renderer = new THREE.WebGLRenderer({canvas:$('view'), antialias:true});
renderer.setPixelRatio(Math.min(window.devicePixelRatio || 1, 2));
renderer.outputColorSpace = THREE.SRGBColorSpace;
renderer.toneMapping=THREE.ACESFilmicToneMapping;
renderer.toneMappingExposure=1.05;
const scene = new THREE.Scene();
// Give the embedded metal/roughness materials broad studio reflections.
const studio=new RoomEnvironment();
const pmrem=new THREE.PMREMGenerator(renderer);
const studioMap=pmrem.fromScene(studio,.04);
scene.environment=studioMap.texture;
scene.environmentIntensity=.75;
studio.dispose();
pmrem.dispose();
scene.background = new THREE.Color(0x1d1c20);
scene.add(new THREE.HemisphereLight(0xdce9e9,0x44332f,2));
const key = new THREE.DirectionalLight(0xffdfae,2.4);key.position.set(3,5,4);scene.add(key);
const grid = new THREE.GridHelper(6,12,0x817766,0x4c4945);scene.add(grid);
const camera = new THREE.PerspectiveCamera(36,1,.01,100);
camera.position.set(3,2,4);
const controls = new OrbitControls(camera,renderer.domElement);
controls.enableDamping=true;
const loader = new GLTFLoader();
let roster, containers=[], selectedFloor=0, tab='floors', current=null, pending=0, chest=null, mixer=null, action=null;

function dispose(root){
  const geometry=new Set(), materials=new Set(), textures=new Set();
  root.traverse(o=>{if(o.geometry)geometry.add(o.geometry);for(const m of (Array.isArray(o.material)?o.material:[o.material]).filter(Boolean)){
    materials.add(m);for(const value of Object.values(m))if(value?.isTexture)textures.add(value);
  }});
  geometry.forEach(x=>x.dispose());materials.forEach(x=>x.dispose());textures.forEach(x=>x.dispose());
}
function clearModel(){
  ++pending;
  mixer=null;action=null;$('breech').hidden=true;
  if(current){scene.remove(current);dispose(current);current=null;}
  $('download').hidden=true;$('download').removeAttribute('href');
}
async function showModel(url, name, roundURL=null){
  const request=++pending;
  $('status').textContent='Loading model…';$('download').hidden=true;
  let base=null,round=null;
  try{
    base=await loader.loadAsync(url);
    if(roundURL)round=await loader.loadAsync(roundURL);
    if(request!==pending){dispose(base.scene);if(round)dispose(round.scene);return;}
    if(current){scene.remove(current);dispose(current);}
    current=new THREE.Group();current.add(base.scene);
    mixer=null;action=null;$('breech').hidden=true;
    const clip=THREE.AnimationClip.findByName(base.animations,'breech_open');
    if(clip){mixer=new THREE.AnimationMixer(base.scene);action=mixer.clipAction(clip);action.setLoop(THREE.LoopOnce,1);action.clampWhenFinished=true;$('breech').hidden=false;}
    if(round){
      const box=new THREE.Box3().setFromObject(base.scene);
      const roundBox=new THREE.Box3().setFromObject(round.scene);
      const center=box.getCenter(new THREE.Vector3()),roundCenter=roundBox.getCenter(new THREE.Vector3());
      const width=box.getSize(new THREE.Vector3()).x;
      round.scene.position.add(new THREE.Vector3(box.max.x+width*.28-roundBox.min.x,center.y-roundCenter.y,center.z-roundCenter.z));
      current.add(round.scene);
    }
    scene.add(current);
    const bounds=new THREE.Box3().setFromObject(current),size=bounds.getSize(new THREE.Vector3()),center=bounds.getCenter(new THREE.Vector3());
    const radius=Math.max(size.length()*.5,.1);
    controls.target.copy(center);camera.position.copy(center).add(new THREE.Vector3(1.7,1.05,2.4).normalize().multiplyScalar(radius*3.3));
    camera.near=Math.max(.001,radius/100);camera.far=Math.max(100,radius*20);camera.updateProjectionMatrix();
    controls.minDistance=radius*.35;controls.maxDistance=radius*12;controls.update();
    grid.position.y=bounds.min.y-.005;
    $('status').textContent='';$('download').href=url;$('download').download=name+'.glb';$('download').hidden=false;
  }catch(error){
    if(base)dispose(base.scene);if(round)dispose(round.scene);
    if(request===pending)$('status').textContent='Could not load model: '+error.message;
  }
}
function selectModel(entry,reference=false){
  chest=null;$('toggle').hidden=true;
  const model=roster.models[entry.id];
  $('title').textContent=(reference?'Material study: ':'')+(model?.name || entry.id);
  $('description').textContent=[reference?'Optional reference only; the doppelganger has no canonical fixed mesh.':'',entry.function || entry.role,entry.reason,model?.description].filter(Boolean).join(' — ');
  $('meta').textContent=model ? [
    model.study,
    model.triangles!=null ? `${model.triangles.toLocaleString()} triangles` : '',
    model.capacity!=null ? `${model.capacity}-round cylinder` : '',
    model.chamberRadius!=null ? `r=${model.chamberRadius} m` : '',
    model.rotationStepDeg!=null ? `${model.rotationStepDeg}° index` : ''
  ].filter(Boolean).join(' · ') : '';
  if(!model?.glb){clearModel();$('status').textContent=`No model path for ${entry.id}`;return;}
  const round=model.round_glb?new URL(model.round_glb,import.meta.url).href:null;
  if(round){
    $('meta').textContent+=' · Original case and matching round';
    if(Array.isArray(model.load_colour) && model.load_colour.length===3){
      const swatch=document.createElement('span');
      swatch.setAttribute('aria-label','Ammunition marking colour');
      swatch.title='Ammunition marking colour';
      swatch.style.cssText='display:inline-block;width:1em;height:1em;margin-left:.5em;vertical-align:middle;border:1px solid #ccc';
      const rgb=model.load_colour.map(v=>Math.round(Math.max(0,Math.min(1,Number(v)||0))*255));
      swatch.style.backgroundColor=`rgb(${rgb.join(',')})`;
      $('meta').append(swatch);
    }
  }
  showModel(new URL(model.glb,import.meta.url).href,entry.id,round);
}
function selectChest(floor,state='closed'){
  const model=containers.find(x=>x.floor===selectedFloor || x.district===floor.district);
  chest={floor,model};$('toggle').hidden=false;
  document.querySelectorAll('#toggle button').forEach(b=>{const selected=b.dataset.state===state;b.classList.toggle('active',selected);b.setAttribute('aria-pressed',String(selected));});
  $('title').textContent=floor.chest?.name || 'Chest';
  $('description').textContent=[`Floor: ${floor.name || floor.district}`,floor.theme && `Theme: ${floor.theme}`,floor.chest?.placement,floor.chest?.donor && `Donor: ${floor.chest.donor}`,floor.chest?.incense && `Incense: ${floor.chest.incense}`,floor.chest?.breach && `Breach: ${floor.chest.breach}`].filter(Boolean).join(' · ');
  $('meta').textContent=state==='closed'?'Closed chest':state==='opened'?'Open ordinary chest':'Revealed mimic';
  if(!model?.[state]){clearModel();$('status').textContent='Container model unavailable';return;}
  showModel(new URL(`./containers/${model[state]}`,import.meta.url).href,`floor-${selectedFloor}-${state}`);
}
function itemButton(label,onClick){const b=document.createElement('button');b.textContent=label;b.onclick=onClick;return b;}
function heading(text){
  const element=document.createElement('strong');
  element.textContent=text;
  $('items').append(element);
}
function showVisitorPool(){
  $('draw-result').textContent='';
  const away=visitorDistrict(roster,selectedFloor,$('position').value);
  if(away===null){
    $('visitors').textContent='Local and roaming denizens only.';
    return;
  }
  const district=roster.floors[away];
  const names=district.enemies.filter(e=>e.id!==district.signature).map(e=>roster.models[e.id].name);
  $('visitors').textContent='1 in '+roster.encounter_rules.ordinary_draw.visitor_one_in+' chance of a visitor from '+district.name+' · '+names.join(', ');
}
function drawEncounter(){
  if(!$('seed').value || !$('seed').reportValidity())return;
  const draw=sampleOrdinary(roster,selectedFloor,$('position').value,$('seed').valueAsNumber);
  selectModel(draw.entry);
  const from=draw.origin==='visitor'?'visiting from '+roster.floors[draw.home].name:
    draw.origin==='universal'?'all-district roamer':'local resident';
  $('draw-result').textContent=roster.models[draw.entry.id].name+' · '+from;
}
$('position').onchange=showVisitorPool;
$('sample').onclick=drawEncounter;
$('next-seed').onclick=()=>{
  if(!$('seed').value || !$('seed').reportValidity())return;
  $('seed').value=String(($('seed').valueAsNumber+1)>>>0);
  drawEncounter();
};
function refresh(){
  document.querySelectorAll('#tabs button').forEach(b=>{const selected=b.dataset.tab===tab;b.classList.toggle('active',selected);b.setAttribute('aria-pressed',String(selected));});
  $('encounter').hidden=tab!=='floors';$('floor').hidden=tab!=='floors';$('items').replaceChildren();
  if(tab==='floors'){
    const floor=roster.floors[selectedFloor];
    if(floor.theme){const p=document.createElement('p');p.textContent=floor.theme;$('items').append(p);}
    showVisitorPool();
    heading('Typical denizens');
    for(const entry of floor.enemies || [])$('items').append(itemButton((entry.id===floor.signature?'★ ':'')+(roster.models[entry.id]?.name || entry.id),()=>selectModel(entry)));
    heading('Roaming denizens');
    for(const entry of roster.universal_denizens)$('items').append(itemButton(roster.models[entry.id].name,()=>selectModel(entry)));
    heading('Special encounters');
    if(floor.chest)$('items').append(itemButton(floor.chest.name+' / mimic',()=>selectChest(floor)));
    $('items').append(itemButton('Doppelganger',()=>{tab='special';refresh();}));
    if(floor.enemies?.length)selectModel(floor.enemies[0]);else if(floor.chest)selectChest(floor);
  }else if(tab==='special'){
    const entry=roster.doppelganger || {};
    clearModel();chest=null;$('toggle').hidden=true;
    $('title').textContent=entry.name || 'Doppelganger';
    $('description').textContent=[entry.appearance,entry.behaviour].filter(Boolean).join(' — ');
    $('status').textContent='Player-derived identity; no canonical fixed mesh. Choose an optional material study.';
    $('meta').textContent='';
    for(const id of entry.references || [])$('items').append(itemButton(`Material study: ${roster.models[id]?.name || id}`,()=>selectModel({id},true)));
  }else{
    const list=roster[tab] || [];
    const groups=new Map();
    for(const entry of list){const role=entry.role==='armour' && entry.suit ? `Armour — ${entry.suit.replaceAll('_',' ')}` : entry.role || 'Other';if(!groups.has(role))groups.set(role,[]);groups.get(role).push(entry);}
    for(const [role,entries] of groups){
      const heading=document.createElement('strong');heading.textContent=role;$('items').append(heading);
      for(const entry of entries)$('items').append(itemButton(roster.models[entry.id]?.name || entry.id,()=>selectModel(entry)));
    }
    if(list.length)selectModel(list[0]);
  }
}
for(const b of document.querySelectorAll('#tabs button'))b.onclick=()=>{tab=b.dataset.tab;refresh();};
$('floor').onchange=e=>{selectedFloor=Number(e.target.value);refresh();};
for(const b of document.querySelectorAll('#toggle button'))b.onclick=()=>{if(chest)selectChest(chest.floor,b.dataset.state);};
const resize=()=>{const {clientWidth:w,clientHeight:h}=$('view');if(w&&h){renderer.setSize(w,h,false);camera.aspect=w/h;camera.updateProjectionMatrix();}};
new ResizeObserver(resize).observe($('stage'));
const clock=new THREE.Clock();
$('breech').addEventListener('click',()=>{if(action){action.reset();action.play();}});
function animate(){requestAnimationFrame(animate);const dt=Math.min(clock.getDelta(),.05);if(mixer)mixer.update(dt);controls.update();renderer.render(scene,camera);}animate();
try{
  const response=await fetch('./roster.json');if(!response.ok)throw Error('roster.json unavailable');roster=await response.json();
  try{const c=await fetch('./containers/index.json');if(c.ok)containers=(await c.json()).entries || [];}
  catch(error){console.warn('Optional container index unavailable',error);}
  roster.floors.forEach((f,i)=>{const option=document.createElement('option');option.value=i;option.textContent=`${i+1}. ${f.name || f.district}`;$('floor').append(option);});
  refresh();resize();
}catch(error){$('status').textContent=`Unable to open lineup: ${error.message}. Serve the repository over HTTP.`;}
